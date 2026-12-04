#include "ui/bar/percent_label.hpp"

#include "core/sysmon.hpp"

namespace shelly::ui::bar {

  PercentLabel::PercentLabel(bool vertical) : vertical_(vertical) {
    add_css_class("shelly-bar-text");
    add_css_class("shelly-bar-percent");
    // D252: no width is reserved; the widget is as wide as its value.
    set_justify(Gtk::Justification::CENTER);
  }

  void PercentLabel::set_percent(std::optional<double> percent) {
    std::string text;
    if (percent) {
      text = vertical_ ? sysmon::format_number(*percent) : sysmon::format_percent(*percent);
    }
    set_value(text);
  }

  void PercentLabel::set_value(const std::string& text) {
    if (get_text().raw() != text) {
      set_text(text);
    }
  }

} // namespace shelly::ui::bar
