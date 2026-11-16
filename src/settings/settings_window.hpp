#pragma once

#include <gtkmm/applicationwindow.h>

namespace shelly::settings {

  // The Settings window (SET-06): a normal application window, default about 960 x 660,
  // minimum 720 x 480, with a compact custom title bar holding the title and a close
  // button.
  //
  // M0 delivers the window and its title bar. The sidebar, the search field and the
  // pages are milestone M2.
  class SettingsWindow : public Gtk::ApplicationWindow {
  public:
    SettingsWindow();
  };

} // namespace shelly::settings
