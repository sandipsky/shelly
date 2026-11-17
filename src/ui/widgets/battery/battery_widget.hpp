#pragma once

#include "ui/bar/bar_widget.hpp"
#include "ui/bar/percent_label.hpp"
#include "ui/components/icon.hpp"

namespace shelly::ui::bar {

  // The Battery widget (BAT-01 to BAT-05; docs/parity/battery.md): a battery glyph for
  // level and charging, with an optional percentage; a mains plug on a machine without a
  // battery (BAT-05, D48).
  //
  //   left click   the popup: battery, brightness, power profile, refresh rate, health
  //   scroll       brightness of this bar's output, 5 % a step (BAT-02)
  //
  // At or under the reference's 10 % while not on mains, glyph and percentage take the
  // error colour (BAT-04). Without a battery the widget hides only when its popup would
  // have nothing to show either (BAT-05, WGT-03).
  class BatteryWidget final : public BarWidget {
  public:
    explicit BatteryWidget(const Context& context);

    void primary_click() override;
    void scroll(int steps) override;

  private:
    void refresh();

    Icon icon_;
    PercentLabel value_;
  };

} // namespace shelly::ui::bar
