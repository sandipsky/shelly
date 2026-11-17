#pragma once

#include "ui/components/icon.hpp"

namespace shelly::ui {

  // Shows that something is under way: a scan, a connection being made (DS-20). A turning
  // Tabler glyph rather than GTK's own spinner, which draws from the icon theme (DS-21,
  // DS-30). With GTK's animations off it stands still (§4.2, reduced motion).
  class Spinner : public Icon {
  public:
    explicit Spinner(IconSize size = IconSize::Panel);

    // Shown and turning, or hidden.
    void set_spinning(bool spinning);
  };

} // namespace shelly::ui
