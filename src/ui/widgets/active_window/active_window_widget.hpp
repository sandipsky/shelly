#pragma once

#include "ui/bar/bar_widget.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/rotated_bin.hpp"

#include <gtkmm/image.h>
#include <gtkmm/label.h>
#include <string>

namespace shelly::ui::bar {

  // The focused window's application icon and title (AW-01 to AW-07;
  // docs/parity/active-window.md).
  //
  //   - The window is the one with keyboard focus, the same on every bar.
  //   - The text is the window's title or the application's name (AW-08).
  //   - The icon comes from the window's desktop entry, with a generic glyph where
  //     there is none (AW-04). The title is cut with an ellipsis and is the first thing
  //     to shrink when the bar runs out of room (BAR-11).
  //   - On a vertical bar the title is turned to read along the bar (AW-05).
  //   - Left click toggles maximize, right click closes (AW-06).
  //   - With no window it shows the configured text, or nothing at all (AW-07).
  class ActiveWindowWidget final : public BarWidget {
  public:
    explicit ActiveWindowWidget(const Context& context);

    void primary_click() override;
    void secondary_click() override;
    // D116: 80 px on a horizontal bar, whatever the title's length.
    [[nodiscard]] bool reserves_minimum_length() const override { return !on_vertical_bar(); }

  private:
    void refresh();
    void refresh_icon(const std::string& app_id);

    Gtk::Image app_icon_;
    Icon fallback_icon_;
    Gtk::Label title_;
    RotatedBin rotated_;
    std::string icon_app_id_; // The app id the icon was last resolved for.
    bool icon_resolved_ = false;
    bool icon_found_ = false; // Whether that app id has an icon in the theme.
  };

} // namespace shelly::ui::bar
