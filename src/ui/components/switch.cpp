#include "ui/components/switch.hpp"

namespace shelly::ui {

  Switch::Switch() {
    add_css_class("shelly-switch");
    set_halign(Gtk::Align::CENTER);
    set_valign(Gtk::Align::CENTER);
  }

  Switch::Switch(bool active) : Switch() { set_active(active); }

} // namespace shelly::ui
