#include "settings/settings_application.hpp"

#include "core/log.hpp"
#include "core/paths.hpp"
#include "settings/settings_window.hpp"
#include "shelly_build_config.hpp"
#include "ui/components/stylesheet.hpp"

#include <gtkmm/window.h>

namespace shelly::settings {

  namespace {

    constexpr log::Domain kLog{"settings"};

  } // namespace

  SettingsApplication::SettingsApplication() : Gtk::Application(SHELLY_APP_ID_SETTINGS) {}

  Glib::RefPtr<SettingsApplication> SettingsApplication::create() {
    return Glib::make_refptr_for_instance<SettingsApplication>(new SettingsApplication());
  }

  void SettingsApplication::on_startup() {
    Gtk::Application::on_startup();

    ui::install_stylesheet();
    ui::add_stylesheet("settings.css");

    // The application icon is the owner-supplied assets/settings.svg, installed (or
    // staged, when running from the build tree) under the application ID.
    Gtk::Window::set_default_icon_name(SHELLY_APP_ID_SETTINGS);

    // Settings edits the same file the shell reads; the file is the only channel
    // between the two processes (CFG-04, CFG-05).
    config_ = std::make_unique<config::Store>(paths::config_file());
    config_->load();
    config_->watch();
    ui::set_font_family(config_->snapshot().get_string("appearance.font_family"));
    config_->connect("appearance.font_family", [this] {
      ui::set_font_family(config_->snapshot().get_string("appearance.font_family"));
    });
    kLog.debug("config: {} ({} problems)", config_->file().string(), config_->problems().size());

    // Read only here: the shell is what applies Appearance > Font to the system (APP-01).
    system_font_ = std::make_unique<services::SystemFont>();
  }

  void SettingsApplication::on_activate() {
    if (window_ == nullptr) {
      window_ = Gtk::make_managed<SettingsWindow>(*config_, *system_font_);
      add_window(*window_);
      window_->signal_close_request().connect(
          [this] {
            window_ = nullptr;
            return false; // Let GTK destroy the window; the application then exits.
          },
          false
      );
    }
    // Opening Settings again focuses the window that is already there (SET-01).
    window_->present();
  }

} // namespace shelly::settings
