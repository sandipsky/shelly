#include "app/shell_application.hpp"

#include "core/log.hpp"
#include "core/paths.hpp"
#include "shelly_build_config.hpp"
#include "ui/components/stylesheet.hpp"

#include <filesystem>
#include <format>
#include <glibmm/miscutils.h>
#include <glibmm/spawn.h>
#include <gtk4-layer-shell.h>
#include <string>
#include <string_view>
#include <vector>

namespace shelly {

  namespace {

    constexpr log::Domain kLog{"shell"};
    constexpr log::Domain kIpcLog{"ipc"};

    // Where each command's feature lands (requirements, section 10).
    std::string_view milestone_of(ipc::Command command) {
      switch (command) {
      case ipc::Command::LauncherToggle:
      case ipc::Command::ClipboardToggle:
      case ipc::Command::SessionToggle:
        return "M4";
      case ipc::Command::WallpaperToggle:
        return "M6";
      case ipc::Command::Lock:
        return "M7";
      case ipc::Command::Settings:
        return "M0";
      }
      return "";
    }

    // The Settings executable: the one next to this binary when there is one (a build
    // tree, or a prefix that is not on PATH), otherwise whatever PATH finds.
    std::string settings_program() {
      std::error_code error;
      const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", error);
      if (!error) {
        const std::filesystem::path sibling = self.parent_path() / "shelly-settings";
        if (std::filesystem::exists(sibling, error)) {
          return sibling.string();
        }
      }
      return "shelly-settings";
    }

  } // namespace

  ShellApplication::ShellApplication()
      : Gtk::Application(SHELLY_APP_ID_SHELL, Gio::Application::Flags::HANDLES_COMMAND_LINE) {}

  Glib::RefPtr<ShellApplication> ShellApplication::create() {
    return Glib::make_refptr_for_instance<ShellApplication>(new ShellApplication());
  }

  void ShellApplication::on_startup() {
    Gtk::Application::on_startup();

    ui::install_stylesheet();

    // 1.4: the compositor must support wlr-layer-shell. A false answer here also shows up
    // when gtk4-layer-shell was linked after libwayland-client (ARCH-20).
    if (gtk_layer_is_supported() != 0) {
      kLog.debug("layer shell available, protocol version {}", gtk_layer_get_protocol_version());
    } else {
      kLog.error("this compositor does not offer wlr-layer-shell; Shelly cannot place its surfaces");
    }

    config_ = std::make_unique<config::Store>(paths::config_file());
    config_->load();
    config_->watch();
    config_->signal_changed().connect([](const std::vector<std::string>& keys) {
      for (const std::string& key : keys) {
        kLog.debug("config changed: {}", key);
      }
    });
    kLog.debug("config: {} ({} problems)", config_->file().string(), config_->problems().size());

    // No surfaces exist before M1, so nothing else keeps the process alive.
    hold();
  }

  void ShellApplication::on_activate() { kLog.debug("shelly {} started", SHELLY_VERSION); }

  int ShellApplication::on_command_line(const Glib::RefPtr<Gio::ApplicationCommandLine>& command_line) {
    int argc = 0;
    char** argv = command_line->get_arguments(argc);
    std::vector<std::string> owned;
    for (int i = 1; i < argc; ++i) {
      owned.emplace_back(argv[i]);
    }
    g_strfreev(argv);
    const std::vector<std::string_view> arguments(owned.begin(), owned.end());
    const ipc::Invocation invocation = ipc::parse_arguments(arguments);

    if (!command_line->is_remote()) {
      // Our own command line: this process is the shell.
      activate();
      return 0;
    }

    if (invocation.kind == ipc::Invocation::Kind::Message) {
      return handle_message(invocation.command, command_line);
    }

    // IPC-01: a second `shelly` prints a message and exits.
    command_line->printerr("shelly: Shelly is already running\n");
    return 1;
  }

  int ShellApplication::handle_message(
      ipc::Command command, const Glib::RefPtr<Gio::ApplicationCommandLine>& command_line
  ) {
    kIpcLog.debug("received '{}'", ipc::to_string(command));

    if (command == ipc::Command::Settings) {
      return open_settings(command_line);
    }

    // The remaining handlers arrive with their features. Until then the command is
    // accepted by the parser and answered honestly rather than silently dropped.
    command_line->printerr(
        Glib::ustring{std::format(
            "shelly: '{}' is not available yet (it arrives with milestone {})\n", ipc::to_string(command),
            milestone_of(command)
        )}
    );
    return 1;
  }

  // `shelly msg settings`: start the Settings app. If it is already open, its own
  // single-instance activation focuses the existing window (SET-01).
  int ShellApplication::open_settings(const Glib::RefPtr<Gio::ApplicationCommandLine>& command_line) {
    const std::vector<std::string> argv = {settings_program()};
    try {
      Glib::spawn_async("", argv, Glib::SpawnFlags::SEARCH_PATH);
    } catch (const Glib::Error& error) {
      kIpcLog.error("cannot start {}: {}", argv.front(), error.what());
      command_line->printerr(
          Glib::ustring{std::format("shelly: cannot start the Settings app: {}\n", std::string{error.what()})}
      );
      return 1;
    }
    return 0;
  }

} // namespace shelly
