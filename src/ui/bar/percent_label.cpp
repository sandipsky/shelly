#include "ui/bar/percent_label.hpp"

#include "core/sysmon.hpp"

namespace shelly::ui::bar {

  namespace {

    // The widest values: "100 %", and "100" on a vertical bar.
    constexpr int kHorizontalChars = 5;
    constexpr int kVerticalChars = 3;

  } // namespace

  PercentLabel::PercentLabel(bool vertical) : vertical_(vertical) {
    add_css_class("shelly-bar-text");
    add_css_class("shelly-bar-percent");
    // Width in characters follows the label's own font, so a change of the bar's font
    // size, weight or family keeps the reservation right without measuring again.
    set_width_chars(vertical_ ? kVerticalChars : kHorizontalChars);
    set_xalign(vertical_ ? 0.5F : 1.0F);
    set_justify(Gtk::Justification::CENTER);
  }

  void PercentLabel::set_percent(std::optional<double> percent) {
    std::string text;
    if (percent) {
      text = vertical_ ? sysmon::format_number(*percent) : sysmon::format_percent(*percent);
    }
    if (get_text().raw() != text) {
      set_text(text);
    }
  }

} // namespace shelly::ui::bar
