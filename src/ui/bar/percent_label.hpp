#pragma once

#include <gtkmm/label.h>
#include <optional>
#include <string>

namespace shelly::ui::bar {

  // The value beside a bar glyph: CPU, RAM, GPU, Battery, Audio.
  //
  //   - "23 %" on a horizontal bar; the number alone ("23") on a vertical one, where
  //     "100 %" would not fit the bar's width. The tooltip carries the unit (D125).
  //   - It is as wide as its value and reserves nothing (D252); the figures are
  //     tabular (bar.css), so the width changes only with the number of digits.
  //   - Without a value it is empty, not "0 %".
  class PercentLabel : public Gtk::Label {
  public:
    explicit PercentLabel(bool vertical);

    void set_percent(std::optional<double> percent);
    // A value that is no percentage (a temperature, an amount of memory), as the widget
    // words it for this bar. Set only when it changed.
    void set_value(const std::string& text);

  private:
    bool vertical_;
  };

} // namespace shelly::ui::bar
