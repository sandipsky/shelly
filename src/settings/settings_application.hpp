#pragma once

#include "core/config/store.hpp"
#include "services/system_font.hpp"

#include <gtkmm/application.h>
#include <memory>

namespace shelly::settings {

  class SettingsWindow;

  // The Settings process: a single-instance Gtk::Application (SET-01). Starting it a
  // second time, from the desktop entry, the launcher or `shelly msg settings`,
  // activates the first instance, which brings its window forward.
  class SettingsApplication : public Gtk::Application {
  public:
    static Glib::RefPtr<SettingsApplication> create();

  protected:
    SettingsApplication();

    void on_startup() override;
    void on_activate() override;

  private:
    std::unique_ptr<config::Store> config_;
    std::unique_ptr<services::SystemFont> system_font_;
    SettingsWindow* window_ = nullptr;
  };

} // namespace shelly::settings
