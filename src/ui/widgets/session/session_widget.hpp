#pragma once

#include "ui/bar/bar_widget.hpp"
#include "ui/components/icon.hpp"

namespace shelly::ui::bar {

  // The Session widget (SES-01 to SES-07): a power glyph. A left click toggles the
  // session panel, centred on this bar's output, or next to the widget with "Open near
  // widget" on (SES-04, MON-03). Tooltip "Session".
  class SessionWidget final : public BarWidget {
  public:
    explicit SessionWidget(const Context& context);

    void primary_click() override;

  private:
    Icon icon_;
  };

} // namespace shelly::ui::bar
