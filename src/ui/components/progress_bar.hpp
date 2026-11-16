#pragma once

#include <gtkmm/progressbar.h>

namespace shelly::ui {

  // A thin bar showing a fraction from 0 to 1 (DS-20): battery level, volume level.
  // Gtk::ProgressBar with Shelly's styling; use set_fraction() for the value.
  class ProgressBar : public Gtk::ProgressBar {
  public:
    ProgressBar();
    explicit ProgressBar(double fraction);
  };

} // namespace shelly::ui
