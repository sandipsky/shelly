#pragma once

#include "ui/bar/bar_widget.hpp"
#include "ui/components/icon.hpp"

namespace shelly::ui::bar {

  // The Clipboard widget (CLW-01 to CLW-03; docs/parity/clipboard.md, "Bar widget"): the
  // clipboard glyph. A left click toggles the clipboard panel, centred on this bar's output
  // (CLW-02, MON-03); right click does nothing, as in the reference (DS-44). It renders
  // nothing while history is off or the compositor offers no data-control protocol
  // (WGT-03). Tooltip "Clipboard history".
  class ClipboardWidget final : public BarWidget {
  public:
    explicit ClipboardWidget(const Context& context);

    void primary_click() override;

  private:
    void refresh();

    Icon icon_;
  };

} // namespace shelly::ui::bar
