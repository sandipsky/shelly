#pragma once

#include "ui/bar/bar_widget.hpp"
#include "ui/components/icon.hpp"

#include <filesystem>
#include <gtkmm/image.h>
#include <gtkmm/label.h>
#include <optional>
#include <string_view>

namespace shelly::ui::bar {

  // Where an icon setting points (LW-02): empty means the default glyph.
  //   "<tabler name>"        a glyph from the bundled font
  //   "bundled:<name>"       data/icons/launcher/<name>.svg
  //   "file:/path/icon.svg"  any SVG file
  // Nothing when the value names an SVG; the path when it does.
  [[nodiscard]] std::optional<std::filesystem::path> launcher_icon_file(std::string_view value);

  // The Launcher widget (LW-01 to LW-04): a trigger for the launcher and nothing more.
  // Icon, text or both, icon first (docs/parity/launcher.md, point 10). A symbolic SVG
  // (its name ends in "-symbolic.svg") takes the bar's foreground colour; any other keeps
  // its own colours (point 9). A left click toggles the launcher, centred on this bar's
  // output (LCH-02, MON-03). Tooltip "Launcher".
  class LauncherWidget final : public BarWidget {
  public:
    explicit LauncherWidget(const Context& context);

    void primary_click() override;

  private:
    void refresh();

    Icon glyph_;
    Gtk::Image image_;
    Gtk::Label text_;
  };

} // namespace shelly::ui::bar
