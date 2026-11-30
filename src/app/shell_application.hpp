#pragma once

#include "compositor/backend.hpp"
#include "core/config/store.hpp"
#include "core/ipc.hpp"
#include "ui/bar/bar_widget.hpp"

#include <gtkmm/application.h>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::services {
  class AppIndex;
  class AudioService;
  class BluetoothService;
  class BrightnessService;
  class CalculatorService;
  class ClipboardService;
  class GamepadService;
  class IdleService;
  class LauncherService;
  class LockKeysService;
  class LockService;
  class LoginSession;
  class NetworkService;
  class NightLightService;
  class NotificationService;
  class PowerModeService;
  class PowerProfilesService;
  class ScreenSaverService;
  class SessionService;
  class SoundService;
  class SystemFont;
  class SystemMonitor;
  class TimeService;
  class UPowerService;
  class WallpaperService;
  class WeatherService;
} // namespace shelly::services

namespace shelly::ui {
  class OsdManager;
  class PanelManager;
  class ToastManager;
  class WallpaperManager;
} // namespace shelly::ui

namespace shelly::ui::bar {
  class BarManager;
}

namespace shelly::ui::lock_ui {
  class LockScreen;
}

namespace shelly {

  // The shell process: a single-instance Gtk::Application (ARCH-01).
  //
  // A second `shelly`, and every `shelly msg ...`, reaches this instance as a remote
  // command line through GApplication. There is no socket of our own.
  class ShellApplication : public Gtk::Application {
  public:
    static Glib::RefPtr<ShellApplication> create();
    ~ShellApplication() override;

  protected:
    ShellApplication();

    void on_startup() override;
    void on_activate() override;
    int on_command_line(const Glib::RefPtr<Gio::ApplicationCommandLine>& command_line) override;

  private:
    // The outputs present, for services that work per output (brightness, night light).
    void sync_outputs();
    // NOT-01, NOT-02: the [notification] keys the service follows.
    void follow_notification_settings();
    // CFG-03: a toast for each new problem in config.toml, once.
    void report_config_problems();
    // The bars, toasts, OSD and wallpapers: made once a relock after a crash is over, so
    // nothing shows before the lock screen (LOCK-22) and nothing is made while locked.
    void create_surfaces();
    // LOCK-24: no toast, OSD or panel while the session is locked.
    void follow_lock();

    // Runs one IPC-01 command. Returns the exit status for the calling `shelly msg`.
    int handle_message(ipc::Command command, const Glib::RefPtr<Gio::ApplicationCommandLine>& command_line);
    int open_settings(const Glib::RefPtr<Gio::ApplicationCommandLine>& command_line);
    int toggle_panel(const char* id, const Glib::RefPtr<Gio::ApplicationCommandLine>& command_line);
    // IPC-02: the output with keyboard focus, as the compositor reports it.
    [[nodiscard]] Glib::RefPtr<Gdk::Monitor> focused_monitor() const;

    // In this order: the bars use the backend and the config, and go first.
    std::unique_ptr<config::Store> config_;
    std::unique_ptr<services::SystemFont> system_font_;
    std::unique_ptr<compositor::Backend> compositor_;
    std::unique_ptr<services::TimeService> time_;
    std::unique_ptr<services::AppIndex> apps_;
    std::unique_ptr<services::SystemMonitor> sysmon_;
    std::unique_ptr<services::AudioService> audio_;
    std::unique_ptr<services::UPowerService> upower_;
    std::unique_ptr<services::PowerProfilesService> power_profiles_;
    std::unique_ptr<services::BrightnessService> brightness_;
    std::unique_ptr<services::NetworkService> network_;
    std::unique_ptr<services::BluetoothService> bluetooth_;
    std::unique_ptr<services::WeatherService> weather_;
    std::unique_ptr<services::NightLightService> night_light_;
    std::unique_ptr<services::LockService> lock_;
    std::unique_ptr<services::LoginSession> login_;
    std::unique_ptr<services::SessionService> session_;
    std::unique_ptr<services::ScreenSaverService> screensaver_;
    std::unique_ptr<services::GamepadService> gamepad_;
    std::unique_ptr<services::IdleService> idle_; // Gives the screens back before the above go.
    std::unique_ptr<services::PowerModeService> power_mode_;
    std::unique_ptr<services::LauncherService> launcher_;
    std::unique_ptr<services::CalculatorService> calculator_;
    std::unique_ptr<services::ClipboardService> clipboard_;
    std::unique_ptr<services::NotificationService> notifications_;
    std::unique_ptr<services::SoundService> sounds_; // Hears the notifications, logind and the lock.
    std::unique_ptr<services::LockKeysService> lock_keys_;
    std::unique_ptr<services::WallpaperService> wallpaper_;
    std::vector<std::string> reported_problems_; // CFG-03: each reported once while it stays.
    std::optional<std::string> last_network_failure_;
    std::unique_ptr<ui::PanelManager> panels_; // Outlives the bars, whose widgets open panels.
    std::unique_ptr<ui::bar::BarManager> bars_;
    std::unique_ptr<ui::ToastManager> toasts_;
    std::unique_ptr<ui::OsdManager> osd_;
    std::unique_ptr<ui::WallpaperManager> wallpapers_;
    sigc::connection wallpaper_startup_; // NFR-03: the wallpapers' latest start.
    // What the bars and `shelly msg` open panels with.
    std::unique_ptr<ui::bar::Services> services_;
    // Last: it refers to most of the above. Destroying it never unlocks (LOCK-22).
    std::unique_ptr<ui::lock_ui::LockScreen> lock_screen_;
  };

} // namespace shelly
