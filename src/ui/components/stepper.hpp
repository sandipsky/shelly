#pragma once

#include "ui/components/icon_button.hpp"

#include <functional>
#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <sigc++/signal.h>
#include <string>

namespace shelly::ui {

  // A whole number with minus and plus buttons (DS-20): bar height, font size,
  // workspace count. The buttons disable themselves at the ends of the range, and the
  // value keeps a fixed width so stepping does not move the buttons (DS-04).
  class Stepper : public Gtk::Box {
  public:
    Stepper(int minimum, int maximum, int step = 1);

    // Clamps to the range. Does not emit signal_value_changed().
    void set_value(int value);
    [[nodiscard]] int value() const { return value_; }

    // Text after the number: " px", " pt".
    void set_unit(const std::string& unit);
    // Writes the value itself instead of number and unit: a slideshow interval in seconds
    // reads "30 min" (WALL-02). The label keeps the width of the widest text it has shown.
    void set_format(std::function<std::string(int)> format);

    // Emitted when the user steps the value.
    [[nodiscard]] sigc::signal<void(int)>& signal_value_changed() { return signal_value_changed_; }

  private:
    void step_by(int delta);
    void refresh();

    IconButton decrease_;
    Gtk::Label value_label_;
    IconButton increase_;
    int minimum_;
    int maximum_;
    int step_;
    int value_;
    std::string unit_;
    std::function<std::string(int)> format_;
    int widest_ = 0;
    sigc::signal<void(int)> signal_value_changed_;
  };

} // namespace shelly::ui
