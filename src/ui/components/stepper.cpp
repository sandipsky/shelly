#include "ui/components/stepper.hpp"

#include <algorithm>
#include <format>
#include <gtkmm/eventcontrollerkey.h>

namespace shelly::ui {

  Stepper::Stepper(int minimum, int maximum, int step)
      : Gtk::Box(Gtk::Orientation::HORIZONTAL, 0),
        decrease_(glyphs::glyph("minus"), "Decrease", IconButton::Size::Small),
        increase_(glyphs::glyph("plus"), "Increase", IconButton::Size::Small), minimum_(minimum), maximum_(maximum),
        step_(step), value_(minimum) {
    add_css_class("shelly-stepper");
    set_halign(Gtk::Align::END);
    set_valign(Gtk::Align::CENTER);

    decrease_.add_css_class("shelly-stepper-button");
    increase_.add_css_class("shelly-stepper-button");
    value_label_.add_css_class("shelly-stepper-value");
    value_label_.add_css_class("shelly-numeric");
    value_label_.set_xalign(0.5F);

    append(decrease_);
    append(value_label_);
    append(increase_);

    decrease_.signal_clicked().connect([this] { step_by(-step_); });
    increase_.signal_clicked().connect([this] { step_by(step_); });

    // Arrow keys step the value from either button, so it works without the pointer (SET-13).
    const auto keys = Gtk::EventControllerKey::create();
    keys->signal_key_pressed().connect(
        [this](guint keyval, guint, Gdk::ModifierType) {
          if (keyval == GDK_KEY_Up || keyval == GDK_KEY_KP_Up) {
            step_by(step_);
            return true;
          }
          if (keyval == GDK_KEY_Down || keyval == GDK_KEY_KP_Down) {
            step_by(-step_);
            return true;
          }
          return false;
        },
        false
    );
    add_controller(keys);

    refresh();
  }

  void Stepper::set_value(int value) {
    value_ = std::clamp(value, minimum_, maximum_);
    refresh();
  }

  void Stepper::set_unit(const std::string& unit) {
    unit_ = unit;
    refresh();
  }

  void Stepper::set_format(std::function<std::string(int)> format) {
    format_ = std::move(format);
    widest_ = 0;
    refresh();
  }

  void Stepper::step_by(int delta) {
    const int next = std::clamp(value_ + delta, minimum_, maximum_);
    if (next == value_) {
      return;
    }
    value_ = next;
    refresh();
    signal_value_changed_.emit(value_);
  }

  void Stepper::refresh() {
    if (format_) {
      // DS-04 as far as it goes: the label never narrows while it lives.
      const std::string text = format_(value_);
      value_label_.set_text(text);
      widest_ = std::max({widest_, static_cast<int>(text.size()), static_cast<int>(format_(maximum_).size())});
      value_label_.set_width_chars(widest_);
    } else {
      value_label_.set_text(std::format("{}{}", value_, unit_));
      const std::size_t widest =
          std::max(std::format("{}{}", minimum_, unit_).size(), std::format("{}{}", maximum_, unit_).size());
      value_label_.set_width_chars(static_cast<int>(widest));
    }

    decrease_.set_sensitive(value_ > minimum_);
    increase_.set_sensitive(value_ < maximum_);
  }

} // namespace shelly::ui
