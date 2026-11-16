#pragma once

#include <gtkmm/switch.h>

namespace shelly::ui {

  // An on/off control (DS-20). Gtk::Switch with Shelly's styling; use its own API
  // (set_active, property_active) for the value.
  class Switch : public Gtk::Switch {
  public:
    Switch();
    explicit Switch(bool active);
  };

} // namespace shelly::ui
