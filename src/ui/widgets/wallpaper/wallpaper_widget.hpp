#pragma once

#include "ui/bar/bar_widget.hpp"
#include "ui/components/icon.hpp"

namespace shelly::ui::bar {

  // The Wallpaper widget (WPW-01 to WPW-04): the reference's wallpaper-selector glyph
  // (Tabler library-photo). A left click toggles the wallpaper popup, centred on this
  // bar's output, or next to the widget with "Open near widget" on (WPW-01, MON-03).
  // Tooltip "Wallpaper".
  class WallpaperWidget final : public BarWidget {
  public:
    explicit WallpaperWidget(const Context& context);

    void primary_click() override;

  private:
    Icon icon_;
  };

} // namespace shelly::ui::bar
