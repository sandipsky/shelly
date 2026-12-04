#include "app/shell_application.hpp"

#include "core/log.hpp"
#include "core/paths.hpp"
#include "services/app_index.hpp"
#include "services/audio_service.hpp"
#include "services/bluetooth_service.hpp"
#include "services/brightness_service.hpp"
#include "services/calculator.hpp"
#include "services/clipboard_service.hpp"
#include "services/gamepad_service.hpp"
#include "services/idle_service.hpp"
#include "services/launcher_service.hpp"
#include "services/lock_keys_service.hpp"
#include "services/lock_service.hpp"
#include "services/login_session.hpp"
#include "services/network_service.hpp"
#include "services/night_light_service.hpp"
#include "services/notification_service.hpp"
#include "services/power_mode_service.hpp"
#include "services/power_profiles_service.hpp"
#include "services/screensaver_service.hpp"
#include "services/session_service.hpp"
#include "services/sound_service.hpp"
#include "services/system_font.hpp"
#include "services/system_monitor.hpp"
#include "services/time_service.hpp"
#include "services/upower_service.hpp"
#include "services/wallpaper_service.hpp"
#include "services/weather_service.hpp"
#include "shelly_build_config.hpp"
#include "ui/bar/bar_manager.hpp"
#include "ui/components/stylesheet.hpp"
#include "ui/lock/lock_screen.hpp"
#include "ui/notifications/toast_manager.hpp"
#include "ui/osd/osd_manager.hpp"
#include "ui/panels/panel_manager.hpp"
#include "ui/panels/shell_panels.hpp"
#include "ui/wallpaper/wallpaper_manager.hpp"

#include <filesystem>
#include <format>
#include <gdk/wayland/gdkwayland.h>
#include <gdkmm/display.h>
#include <gdkmm/monitor.h>
#include <gdkmm/seat.h>
#include <glibmm/main.h>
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

    // NFR-03: the wallpapers start once a bar is on screen, and at the latest this long
    // after the bars were made.
    constexpr unsigned int kWallpaperStartupMs = 1000;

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
    ui::add_stylesheet("bar.css");
    ui::add_stylesheet("panels.css");
    ui::add_stylesheet("lock.css");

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

    // DS-12: the font family of every Shelly surface follows Appearance > Font family.
    const auto apply_font = [this] { ui::set_font_family(config_->snapshot().get_string("appearance.font_family")); };
    apply_font();
    config_->connect("appearance.font_family", apply_font);

    // APP-01, APP-02: the family is also the system UI font, and the size is that font's
    // size. The shell applies them when they change, so a hand edit of config.toml takes
    // effect too (CFG-05); "" and 0 leave the system's own value alone (APP-04). At
    // start-up only a change made while the shell was stopped is applied, so a font
    // chosen in another tool since then stays (D120).
    system_font_ = std::make_unique<services::SystemFont>();
    const std::filesystem::path font_record = paths::state_dir() / "system-font.ini";
    const auto configured_font = [this] {
      const config::Snapshot& snapshot = config_->snapshot();
      return services::ConfiguredFont{
          snapshot.get_string("appearance.font_family"), snapshot.get_int("appearance.system_font_size")
      };
    };
    system_font_->follow_at_start(font_record, configured_font());
    const auto follow_font = [this, font_record, configured_font] {
      system_font_->follow(font_record, configured_font());
    };
    config_->connect("appearance.font_family", follow_font);
    config_->connect("appearance.system_font_size", follow_font);

    // ARCH-12: the backend for this compositor, chosen from the environment.
    compositor_ = compositor::create_backend();
    kLog.debug("compositor backend: {}", compositor_->name());
    if (log::verbose()) {
      // What the backend reports, for diagnosing a compositor from a --verbose log.
      compositor_->signal_workspaces_changed().connect([this] {
        std::string line;
        for (const compositor::Workspace& workspace : compositor_->workspaces()) {
          line += std::format(
              " [{}{}{}{} {}@{}]", workspace.focused ? "F" : (workspace.active ? "a" : "-"),
              workspace.occupied ? "o" : "-", workspace.urgent ? "u" : "-",
              workspace.number > 0 ? std::format("#{}", workspace.number) : std::string{}, workspace.name,
              workspace.output
          );
        }
        kLog.debug("workspaces:{}", line);
      });
      compositor_->signal_active_window_changed().connect([this] {
        const std::optional<compositor::Window>& window = compositor_->active_window();
        kLog.debug(
            "active window: {}",
            window ? std::format("{} \"{}\" on {}", window->app_id, window->title, window->output) : "none"
        );
      });
    }

    // ARCH-21: extra protocols go on GDK's own connection and seat.
    wl_display* wayland = nullptr;
    wl_seat* seat = nullptr;
    if (GdkDisplay* display = gdk_display_get_default(); display != nullptr && GDK_IS_WAYLAND_DISPLAY(display)) {
      wayland = gdk_wayland_display_get_wl_display(display);
      if (GdkSeat* default_seat = gdk_display_get_default_seat(display); default_seat != nullptr) {
        seat = gdk_wayland_seat_get_wl_seat(default_seat);
      }
    }

    // MON-01: one bar per output.
    time_ = std::make_unique<services::TimeService>();
    apps_ = std::make_unique<services::AppIndex>();
    sysmon_ = std::make_unique<services::SystemMonitor>();
    // GPU-03: which card the GPU widget reports.
    const auto follow_gpu = [this] {
      sysmon_->set_gpu(
          gpu::kind_from_id(config_->snapshot().get_string("widget.gpu.device")).value_or(gpu::Kind::Discrete)
      );
    };
    follow_gpu();
    config_->connect("widget.gpu.device", follow_gpu);
    audio_ = std::make_unique<services::AudioService>();
    upower_ = std::make_unique<services::UPowerService>();
    power_profiles_ = std::make_unique<services::PowerProfilesService>();
    brightness_ = std::make_unique<services::BrightnessService>();
    // Brightness follows the outputs: each backlight is matched to the output it lights.
    if (const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default()) {
      display->get_monitors()->signal_items_changed().connect([this](guint, guint, guint) { sync_outputs(); });
    }
    sync_outputs();
    network_ = std::make_unique<services::NetworkService>();
    bluetooth_ = std::make_unique<services::BluetoothService>();
    const auto follow_connect_pass = [this] {
      bluetooth_->set_connect_when_enabled(config_->snapshot().get_bool("widget.bluetooth.connect_when_enabled"));
    };
    follow_connect_pass();
    config_->connect("widget.bluetooth.connect_when_enabled", follow_connect_pass);

    // WX-04: the place is the shared [location]; both coordinates make a place.
    weather_ = std::make_unique<services::WeatherService>(paths::cache_dir() / "weather.json");
    const auto follow_location = [this] {
      const config::Snapshot& snapshot = config_->snapshot();
      if (!snapshot.is_set("location.latitude") || !snapshot.is_set("location.longitude")) {
        weather_->set_location(std::nullopt);
        return;
      }
      weather_->set_location(
          services::WeatherService::Location{
              snapshot.get_string("location.name"), snapshot.get_number("location.latitude"),
              snapshot.get_number("location.longitude")
          }
      );
    };
    follow_location();
    for (const char* key : {"location.name", "location.latitude", "location.longitude"}) {
      config_->connect(key, follow_location);
    }
    // §6.10: night light, on the outputs sync_outputs() passes.
    night_light_ = std::make_unique<services::NightLightService>(*config_, wayland);
    sync_outputs();
    // LOCK-09: locking, as the session actions, IPC and logind ask for it.
    lock_ = std::make_unique<services::LockService>(*config_);
    login_ = std::make_unique<services::LoginSession>();
    session_ = std::make_unique<services::SessionService>(*compositor_, *lock_);
    // §6.9: idle handling, with the inhibits of applications and the controllers' input.
    screensaver_ = std::make_unique<services::ScreenSaverService>();
    gamepad_ = std::make_unique<services::GamepadService>();
    idle_ = std::make_unique<services::IdleService>(
        services::IdleService::Peers{
            *config_, *compositor_, *lock_, *session_, *login_, *upower_, *screensaver_, *gamepad_
        },
        wayland, seat
    );
    // PWR-30: the refresh rate and power profile of each power source.
    power_mode_ = std::make_unique<services::PowerModeService>(
        services::PowerModeService::Peers{*config_, *compositor_, *upower_, *power_profiles_, *idle_}
    );
    // A clock that jumped while asleep: the night-light schedule looks again at once.
    login_->signal_prepare_for_sleep().connect([this](bool sleeping) {
      if (!sleeping) {
        night_light_->refresh();
      }
    });
    launcher_ = std::make_unique<services::LauncherService>(*apps_, paths::state_dir() / "launcher-usage.json");
    calculator_ = std::make_unique<services::CalculatorService>();

    // ARCH-27: clipboard history through data-control, on GDK's connection and seat.
    clipboard_ = std::make_unique<services::ClipboardService>(wayland, seat, paths::state_dir() / "clipboard");
    const auto follow_clipboard = [this] {
      const config::Snapshot& snapshot = config_->snapshot();
      clipboard_->set_options(
          services::ClipboardService::Options{
              .enabled = snapshot.get_bool("widget.clipboard.enabled"),
              .keep_from_closed_apps = snapshot.get_bool("widget.clipboard.keep_from_closed_apps"),
              .max_entries = static_cast<std::size_t>(snapshot.get_int("widget.clipboard.history_max_entries")),
          }
      );
    };
    follow_clipboard();
    for (const char* key :
         {"widget.clipboard.enabled", "widget.clipboard.keep_from_closed_apps",
          "widget.clipboard.history_max_entries"}) {
      config_->connect(key, follow_clipboard);
    }

    // NOT-01: the notification daemon and its history ($XDG_STATE_HOME/shelly, NOT-05).
    notifications_ = std::make_unique<services::NotificationService>(*apps_, paths::state_dir());
    // §6.11: the event sounds: startup, shutdown, USB devices and notifications.
    sounds_ = std::make_unique<services::SoundService>(
        services::SoundService::Peers{*config_, *notifications_, *lock_, *login_}
    );
    follow_notification_settings();
    for (const char* key :
         {"notification.enable_daemon", "notification.keep_dismissed_in_history",
          "notification.history_retention_hours", "notification.filter", "notification.filter_order"}) {
      config_->connect(key, [this] { follow_notification_settings(); });
    }
    lock_keys_ = std::make_unique<services::LockKeysService>();
    // WALL-01 to WALL-08: the chosen wallpapers, folders, decoding and the slideshow.
    wallpaper_ =
        std::make_unique<services::WallpaperService>(*config_, *compositor_, paths::state_dir(), paths::cache_dir());

    // D54: a failed Wi-Fi connection is also a toast.
    network_->signal_changed().connect([this] {
      const std::optional<services::NetworkService::Failure>& failure = network_->failure();
      std::optional<std::string> key;
      if (failure) {
        key = failure->ssid + '\n' + failure->text;
      }
      if (key && key != last_network_failure_) {
        notifications_->notify(
            services::NotificationService::Internal{
                .app_name = "Network",
                .summary = std::format("Could not connect to {}", failure->ssid),
                .body = failure->text,
                .urgency = notifications::Urgency::Critical,
                .glyph = "wifi-off",
            }
        );
      }
      last_network_failure_ = std::move(key);
    });
    // D136: Bluetooth devices connecting or dropping on their own, when asked for.
    bluetooth_->signal_notice().connect([this](const services::BluetoothService::Notice& notice) {
      if (!config_->snapshot().get_bool("widget.bluetooth.connection_notifications")) {
        return;
      }
      notifications_->notify(
          services::NotificationService::Internal{
              .app_name = "Bluetooth",
              .summary = notice.title,
              .body = notice.body,
              .urgency = notice.error ? notifications::Urgency::Critical : notifications::Urgency::Normal,
              .glyph = "bluetooth",
          }
      );
    });

    // DS-42. Hyprland delivers pointer events to a layer surface only when it may take
    // the keyboard, so the click shields ask for it there (D8).
    panels_ = std::make_unique<ui::PanelManager>(*this, compositor_->name() == "hyprland");
    panels_->set_focused_monitor([this] { return focused_monitor(); });
    services_ = std::make_unique<ui::bar::Services>(ui::bar::Services{
        *config_, *compositor_, *time_, *apps_, *panels_, *sysmon_, *audio_, *upower_, *power_profiles_, *brightness_,
        *network_, *bluetooth_, *weather_, *session_, *launcher_, *calculator_, *clipboard_, *notifications_,
        *wallpaper_
    });

    // §6.6: the lock screen. LOCK-22: when the shell died while locked, it locks again
    // before any other surface is made.
    lock_screen_ = std::make_unique<ui::lock_ui::LockScreen>(ui::lock_ui::LockScreen::Services{
        *config_, *compositor_, *lock_, *login_, *session_, *notifications_, *wallpaper_, *time_
    });
    lock_->signal_changed().connect([this] { follow_lock(); });
    lock_screen_->relock_if_marked([this] { create_surfaces(); });

    // The shell outlives its surfaces: with every output unplugged there is no bar,
    // and the process must still be there when one comes back.
    hold();
  }

  void ShellApplication::create_surfaces() {
    if (bars_) {
      return;
    }
    bars_ = std::make_unique<ui::bar::BarManager>(*this, *services_);

    // NOT-02, NOT-04: toasts; OSD-01 to OSD-04: the on-screen display.
    toasts_ = std::make_unique<ui::ToastManager>(*config_, *compositor_, *notifications_);
    osd_ = std::make_unique<ui::OsdManager>(
        *config_, *compositor_,
        ui::OsdManager::Sources{
            *audio_, *brightness_, *bluetooth_, *power_profiles_, *notifications_, *lock_keys_, *night_light_
        }
    );

    // WALL-05: one background surface per output. NFR-03: their GL set-up (a context and
    // the transition shaders per output) waits until a bar is on screen, or a second at
    // most, so that a slow GPU or a software renderer never holds the bar back.
    const auto make_wallpapers = [this] {
      if (wallpapers_) {
        return;
      }
      wallpaper_startup_.disconnect();
      wallpapers_ = std::make_unique<ui::WallpaperManager>(*config_, *compositor_, *wallpaper_);
      follow_lock();
    };
    wallpaper_startup_ = Glib::signal_timeout().connect(
        [make_wallpapers] {
          make_wallpapers();
          return false;
        },
        kWallpaperStartupMs
    );
    bars_->when_painted(make_wallpapers);
    follow_lock();

    // CFG-03: problems in config.toml reach the user as a toast, once each.
    config_->signal_problems_changed().connect([this] { report_config_problems(); });
    report_config_problems();
  }

  void ShellApplication::follow_lock() {
    const bool locked = lock_->active();
    // docs/parity/lockscreen.md: ScreenSaver's ActiveChanged follows the lock.
    screensaver_->set_active(lock_->state() == services::LockService::State::Locked);
    panels_->set_locked(locked);
    if (bars_) {
      bars_->set_held(locked);
    }
    if (wallpapers_) {
      wallpapers_->set_held(locked);
    }
    if (toasts_) {
      toasts_->set_suppressed(locked);
    }
    if (osd_) {
      osd_->set_suppressed(locked);
    }
  }

  void ShellApplication::sync_outputs() {
    std::vector<std::string> connectors;
    std::vector<wl_output*> outputs;
    if (const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default()) {
      const bool wayland = GDK_IS_WAYLAND_DISPLAY(display->gobj());
      const Glib::RefPtr<Gio::ListModel> monitors = display->get_monitors();
      for (guint i = 0; i < monitors->get_n_items(); ++i) {
        if (auto monitor = std::dynamic_pointer_cast<Gdk::Monitor>(monitors->get_object(i))) {
          connectors.push_back(monitor->get_connector().raw());
          if (wayland) {
            outputs.push_back(gdk_wayland_monitor_get_wl_output(monitor->gobj()));
          }
        }
      }
    }
    brightness_->set_outputs(std::move(connectors));
    if (night_light_) {
      night_light_->set_outputs(std::move(outputs)); // NL-10: every output, hot-plugged ones too.
    }
  }

  void ShellApplication::follow_notification_settings() {
    const config::Snapshot& snapshot = config_->snapshot();
    notifications_->set_options(
        services::NotificationService::Options{
            .keep_dismissed = snapshot.get_bool("notification.keep_dismissed_in_history"),
            .retention_hours = static_cast<int>(snapshot.get_int("notification.history_retention_hours")),
        }
    );
    notifications_->set_filters(
        notifications::filters_from_config(
            snapshot.members("notification.filter"), snapshot.get_list("notification.filter_order")
        )
    );
    notifications_->set_daemon_enabled(snapshot.get_bool("notification.enable_daemon"));
  }

  // CFG-03: a problem is reported once, and again only if it went away and came back.
  // Many at once (a file from another version) make one toast that says how many.
  void ShellApplication::report_config_problems() {
    constexpr std::size_t kMostToasts = 3;
    std::vector<std::string> current;
    std::vector<const config::Problem*> fresh;
    for (const config::Problem& problem : config_->problems()) {
      std::string text = config::format_problem(problem, config_->file());
      if (std::ranges::find(reported_problems_, text) == reported_problems_.end()) {
        fresh.push_back(&problem);
      }
      current.push_back(std::move(text));
    }
    reported_problems_ = std::move(current);
    if (fresh.empty()) {
      return;
    }
    const auto describe = [](const config::Problem& problem) {
      std::string text = problem.key.empty() ? problem.message : std::format("{}: {}", problem.key, problem.message);
      if (problem.line > 0) {
        text += std::format(" (line {})", problem.line);
      }
      return text;
    };
    if (fresh.size() > kMostToasts) {
      notifications_->notify(
          services::NotificationService::Internal{
              .summary = std::format("{} problems in config.toml", fresh.size()),
              .body = std::format("{}. Run shelly --check-config to see them all.", describe(*fresh.front())),
              .urgency = notifications::Urgency::Normal,
              .glyph = "alert-triangle",
          }
      );
      return;
    }
    for (const config::Problem* problem : fresh) {
      const bool error = problem->severity == config::Problem::Severity::Error;
      notifications_->notify(
          services::NotificationService::Internal{
              .summary = error ? "config.toml cannot be read" : "Config problem",
              .body = describe(*problem),
              .urgency = error ? notifications::Urgency::Critical : notifications::Urgency::Normal,
              .glyph = "alert-triangle",
          }
      );
    }
  }

  Glib::RefPtr<Gdk::Monitor> ShellApplication::focused_monitor() const {
    const std::string connector = compositor_->focused_output();
    const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default();
    if (connector.empty() || !display) {
      return {};
    }
    const Glib::RefPtr<Gio::ListModel> monitors = display->get_monitors();
    for (guint i = 0; i < monitors->get_n_items(); ++i) {
      auto monitor = std::dynamic_pointer_cast<Gdk::Monitor>(monitors->get_object(i));
      if (monitor && monitor->get_connector() == connector) {
        return monitor;
      }
    }
    return {};
  }

  // Declared here, where the types of the members are complete.
  ShellApplication::~ShellApplication() { wallpaper_startup_.disconnect(); }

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

    switch (command) {
    case ipc::Command::Settings:
      return open_settings(command_line);
    case ipc::Command::LauncherToggle:
      return toggle_panel(ui::kLauncherPanel, command_line);
    case ipc::Command::ClipboardToggle:
      return toggle_panel(ui::kClipboardPanel, command_line);
    case ipc::Command::SessionToggle:
      return toggle_panel(ui::kSessionPanel, command_line);
    case ipc::Command::WallpaperToggle:
      return toggle_panel(ui::kWallpaperPanel, command_line);
    case ipc::Command::Lock:
      // IPC-01, LOCK-09; a lock that cannot happen says why (D23).
      if (const std::optional<std::string> reason = lock_->lock()) {
        command_line->printerr(Glib::ustring{std::format("shelly: Locking is not available: {}\n", *reason)});
        return 1;
      }
      return 0;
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

  // IPC-01, IPC-02: open or close a panel on the focused output. A panel that cannot open
  // says why, with exit status 1 (D23).
  int ShellApplication::toggle_panel(const char* id, const Glib::RefPtr<Gio::ApplicationCommandLine>& command_line) {
    if (const std::optional<std::string> reason = ui::toggle_from_ipc(id, *services_)) {
      kIpcLog.debug("cannot open the {} panel: {}", id, *reason);
      command_line->printerr(Glib::ustring{std::format("shelly: {}\n", *reason)});
      return 1;
    }
    return 0;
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
