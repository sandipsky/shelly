#pragma once

#include "compositor/backend.hpp"
#include "core/config/store.hpp"
#include "core/ipc.hpp"

#include <gtkmm/application.h>
#include <memory>

namespace shelly::services {
  class AppIndex;
  class SystemFont;
  class TimeService;
} // namespace shelly::services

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
    // Runs one IPC-01 command. Returns the exit status for the calling `shelly msg`.
    int handle_message(ipc::Command command, const Glib::RefPtr<Gio::ApplicationCommandLine>& command_line);
    int open_settings(const Glib::RefPtr<Gio::ApplicationCommandLine>& command_line);

    // In this order: the bars use the backend and the config, and go first.
    std::unique_ptr<config::Store> config_;
    std::unique_ptr<services::SystemFont> system_font_;
    std::unique_ptr<compositor::Backend> compositor_;
    std::unique_ptr<services::TimeService> time_;
    std::unique_ptr<services::AppIndex> apps_;
    std::unique_ptr<ui::bar::BarManager> bars_;
  };

} // namespace shelly
