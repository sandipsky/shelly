#pragma once

#include "compositor/backend.hpp"
#include "core/config/store.hpp"
#include "core/ipc.hpp"
#include "ui/bar/bar_widget.hpp"

#include <gtkmm/application.h>
#include <memory>

namespace shelly::services {
  class AppIndex;
  class AudioService;
  class BluetoothService;
  class BrightnessService;
  class CalculatorService;
  class ClipboardService;
  class LauncherService;
  class NetworkService;
  class PowerProfilesService;
  class SessionService;
  class SystemFont;
  class SystemMonitor;
  class TimeService;
  class UPowerService;
  class WeatherService;
} // namespace shelly::services

namespace shelly::ui {
  class PanelManager;
}

namespace shelly::ui::bar {
  class BarManager;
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
    // The connectors of the outputs present, for services that work per output.
    void sync_outputs();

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
    std::unique_ptr<services::SessionService> session_;
    std::unique_ptr<services::LauncherService> launcher_;
    std::unique_ptr<services::CalculatorService> calculator_;
    std::unique_ptr<services::ClipboardService> clipboard_;
    std::unique_ptr<ui::PanelManager> panels_; // Outlives the bars, whose widgets open panels.
    std::unique_ptr<ui::bar::BarManager> bars_;
    // What the bars and `shelly msg` open panels with.
    std::unique_ptr<ui::bar::Services> services_;
  };

} // namespace shelly
