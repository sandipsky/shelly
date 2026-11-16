#include "ui/components/progress_bar.hpp"

namespace shelly::ui {

  ProgressBar::ProgressBar() {
    add_css_class("shelly-progress");
    set_valign(Gtk::Align::CENTER);
    set_hexpand(true);
  }

  ProgressBar::ProgressBar(double fraction) : ProgressBar() { set_fraction(fraction); }

} // namespace shelly::ui
