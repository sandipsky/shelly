#pragma once

#include <gtkmm/label.h>
#include <optional>

namespace shelly::ui::bar {

  // The percentage beside a bar glyph: CPU, RAM, Battery, Audio.
  //
  //   - "23 %" on a horizontal bar; the number alone ("23") on a vertical one, where
  //     "100 %" would not fit the bar's width. The tooltip carries the unit (D125).
  //   - DS-04: it reserves the width of its widest value, so the bar never shifts
  //     when the value changes, and is drawn in tabular figures (bar.css).
  //   - Without a value it is an empty slot of that width, not "0 %".
  class PercentLabel : public Gtk::Label {
  public:
    explicit PercentLabel(bool vertical);

    void set_percent(std::optional<double> percent);

  private:
    bool vertical_;
  };

} // namespace shelly::ui::bar
