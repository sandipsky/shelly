// Launching follows Noctalia v5.5.0's src/launcher/app_provider.cpp,
// src/system/desktop_entry_launch.cpp and src/system/process.cpp.
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.

#include "services/launcher_service.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/private_file.hpp"
#include "core/serial_worker.hpp"

#include <cstdlib>
#include <glib.h>
#include <unistd.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"launcher"};

    // A usage file is a small JSON map; anything larger is not ours.
    constexpr std::size_t kMaxUsageBytes = 4 * 1024 * 1024;

    // The reference's limits for the D-Bus activation probe and call.
    constexpr int kNameHasOwnerMs = 200;
    constexpr int kActivateMs = 500;

    bool program_exists(const std::string& program) {
      if (program.find('/') != std::string::npos) {
        return ::access(program.c_str(), X_OK) == 0;
      }
      char* found = g_find_program_in_path(program.c_str());
      const bool exists = found != nullptr;
      g_free(found);
      return exists;
    }

    std::string environment(const char* name) {
      const char* value = std::getenv(name);
      return value != nullptr ? std::string{value} : std::string{};
    }

    // In the launched program, before exec: a session of its own, so it does not go
    // when the shell's session leader does (LCH-07).
    void child_setup(gpointer) { ::setsid(); }

  } // namespace

  LauncherService::LauncherService(AppIndex& apps, std::filesystem::path usage_file)
      : apps_(apps), usage_file_(std::move(usage_file)), context_(g_main_context_ref_thread_default()),
        alive_(std::make_shared<bool>(true)), worker_(std::make_unique<SerialWorker>()) {
    // The counts arrive a moment after start-up; until then nothing is boosted.
    worker_->post([this, file = usage_file_, context = context_, alive = std::weak_ptr<bool>{alive_}] {
      auto usage = std::make_shared<std::map<std::string, int>>();
      if (const std::optional<std::string> text = private_file::read(file, kMaxUsageBytes)) {
        *usage = launcher::parse_usage(*text);
      }
      post_to_main_context(context, [this, alive, usage] {
        if (alive.expired()) {
          return;
        }
        // Launches counted before the file was read are added to it.
        for (const auto& [path, count] : usage_) {
          (*usage)[path] += count;
        }
        usage_ = std::move(*usage);
      });
    });
  }

  LauncherService::~LauncherService() {
    worker_.reset(); // Writes already queued still land.
    alive_.reset();
    g_main_context_unref(context_);
  }

  std::vector<launcher::Ranked> LauncherService::query(std::string_view text, bool recent_first) const {
    const std::vector<LaunchableApp>& apps = apps_.launchable();
    std::function<int(std::size_t)> launches;
    // LCH-09: the list for an empty query ignores the launch counts unless asked to use
    // them; a typed query always has the reference's boost (LCH-04).
    if (recent_first || !text.empty()) {
      launches = [this, &apps](std::size_t index) {
        const auto found = usage_.find(apps[index].path);
        return found != usage_.end() ? found->second : 0;
      };
    }
    return launcher::rank(
        text, apps.size(), [&apps](std::size_t index) -> const launcher::Searchable& { return apps[index].searchable; },
        launches
    );
  }

  void LauncherService::record(const std::string& path) {
    if (path.empty()) {
      return;
    }
    ++usage_[path];
    worker_->post([file = usage_file_, text = launcher::serialize_usage(usage_)] { private_file::write(file, text); });
  }

  void LauncherService::launch(const LaunchableApp& app, std::string activation_token, std::function<void(bool)> done) {
    if (!app.dbus_activatable) {
      exec(app, activation_token, done);
      return;
    }
    // D-Bus activation only for an application that already runs; anything else starts
    // from Exec (docs/parity/launcher.md, "D-Bus activation first").
    GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
    if (bus == nullptr) {
      exec(app, activation_token, done);
      return;
    }
    const LaunchableApp copy = app;
    dbus::call(
        bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner",
        g_variant_new("(s)", app.id.c_str()), lifetime_,
        [this, bus, copy, token = std::move(activation_token), done](dbus::Reply reply) {
          bool running = false;
          if (reply.ok() && reply.reply) {
            dbus::Variant value = dbus::own(g_variant_get_child_value(reply.reply.get(), 0));
            running = dbus::as_bool(value.get());
          }
          if (!running) {
            g_object_unref(bus);
            exec(copy, token, done);
            return;
          }
          GVariantBuilder platform;
          g_variant_builder_init(&platform, G_VARIANT_TYPE_VARDICT);
          if (!token.empty()) {
            g_variant_builder_add(&platform, "{sv}", "desktop-startup-id", g_variant_new_string(token.c_str()));
            g_variant_builder_add(&platform, "{sv}", "activation-token", g_variant_new_string(token.c_str()));
          }
          const std::string object_path = launcher::dbus_object_path(copy.id);
          dbus::call(
              bus, copy.id.c_str(), object_path.c_str(), "org.freedesktop.Application", "Activate",
              g_variant_new("(a{sv})", &platform), lifetime_,
              [this, copy, token, done](dbus::Reply activated) {
                if (activated.ok()) {
                  kLog.debug("activated {} over D-Bus", copy.id);
                  record(copy.path);
                  done(true);
                  return;
                }
                exec(copy, token, done);
              },
              kActivateMs
          );
          g_object_unref(bus);
        },
        kNameHasOwnerMs
    );
  }

  void
  LauncherService::exec(const LaunchableApp& app, const std::string& token, const std::function<void(bool)>& done) {
    launcher::PrepareOptions options;
    options.exists = program_exists;
    options.terminal_variable = environment("TERMINAL");
    options.home = g_get_home_dir();
    const std::optional<std::vector<std::string>> command = launcher::prepare_command(app.exec, app.terminal, options);
    if (!command) {
      kLog.warning(
          "cannot launch {}: {}", app.id, app.terminal ? "no terminal found, or nothing to run" : "nothing to run"
      );
      done(false);
      return;
    }

    std::vector<char*> argv;
    for (const std::string& word : *command) {
      argv.push_back(const_cast<char*>(word.c_str()));
    }
    argv.push_back(nullptr);

    gchar** envp = g_get_environ();
    if (!token.empty()) {
      // LCH-07: the token lets the new window take focus.
      envp = g_environ_setenv(envp, "XDG_ACTIVATION_TOKEN", token.c_str(), TRUE);
      envp = g_environ_setenv(envp, "DESKTOP_STARTUP_ID", token.c_str(), TRUE);
    }
    const char* directory = app.working_directory.empty() ? nullptr : app.working_directory.c_str();
    GError* error = nullptr;
    // Without G_SPAWN_DO_NOT_REAP_CHILD, GLib starts the program through an intermediate
    // child that exits at once, so it is not the shell's child; a failed exec is reported
    // here. stdin is /dev/null by default.
    const auto flags =
        static_cast<GSpawnFlags>(G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL);
    const bool ok = g_spawn_async(directory, argv.data(), envp, flags, &child_setup, nullptr, nullptr, &error) != 0;
    g_strfreev(envp);
    if (!ok) {
      kLog.warning("cannot launch {}: {}", app.id, error != nullptr ? error->message : "unknown error");
      g_clear_error(&error);
      done(false);
      return;
    }
    kLog.debug("launched {}", app.id);
    record(app.path);
    done(true);
  }

} // namespace shelly::services
