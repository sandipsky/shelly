#include "ui/components/slider.hpp"

#include "core/tokens.hpp"

#include <algorithm>
#include <cmath>
#include <format>

namespace shelly::ui {

  Slider::Slider(double minimum, double maximum, double step)
      : Gtk::Box(Gtk::Orientation::HORIZONTAL, tokens::space_3), minimum_(minimum), maximum_(maximum) {
    add_css_class("shelly-slider");
    set_valign(Gtk::Align::CENTER);

    scale_.set_range(minimum, maximum);
    scale_.set_increments(step, step * 10.0);
    scale_.set_draw_value(false);
    scale_.set_hexpand(true);
    scale_.set_valign(Gtk::Align::CENTER);
    scale_.set_size_request(tokens::slider_min_width, -1);
    append(scale_);

    value_label_.add_css_class("shelly-slider-value");
    value_label_.add_css_class("shelly-numeric");
    value_label_.set_xalign(1.0F);
    append(value_label_);

    formatter_ = [](double value) { return std::format("{}", static_cast<long long>(std::llround(value))); };

    scale_.signal_value_changed().connect([this] {
      refresh_label();
      if (!updating_) {
        signal_value_changed_.emit(scale_.get_value());
      }
    });
    refresh_label();
  }

  void Slider::set_value(double value) {
    // A value set from code (a config reload) is not a user edit: no signal.
    updating_ = true;
    scale_.set_value(value);
    updating_ = false;
  }

  double Slider::value() const { return scale_.get_value(); }

  void Slider::set_formatter(Formatter formatter) {
    formatter_ = std::move(formatter);
    refresh_label();
  }

  void Slider::set_unit(const std::string& unit, double scale) {
    set_formatter([unit, scale](double value) {
      return std::format("{}{}", static_cast<long long>(std::llround(value * scale)), unit);
    });
  }

  void Slider::refresh_label() {
    value_label_.set_text(formatter_(scale_.get_value()));

    // DS-04: hold the width of the widest value so the row does not move while dragging.
    const std::size_t widest = std::max(formatter_(minimum_).size(), formatter_(maximum_).size());
    value_label_.set_width_chars(static_cast<int>(widest));
  }

} // namespace shelly::ui
