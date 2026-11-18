#pragma once

#include "settings/shell_presence.hpp"
#include "ui/components/button.hpp"
#include "ui/components/row.hpp"

#include <sigc++/connection.h>

namespace shelly::settings {

  // WALL-04: the Wallpaper page's button that opens the wallpaper picker, the same popup
  // as the Wallpaper widget's. Settings is another process, so it asks the shell through
  // its own IPC, `shelly msg wallpaper toggle` (IPC-01; docs/parity/wallpaper.md, point 18).
  // While the shell is not running the button is disabled and says so (SET-14).
  class WallpaperPickerRow : public ui::Row {
  public:
    WallpaperPickerRow();
    ~WallpaperPickerRow() override;
    WallpaperPickerRow(const WallpaperPickerRow&) = delete;
    WallpaperPickerRow& operator=(const WallpaperPickerRow&) = delete;

  private:
    void refresh();
    void open_picker();

    ShellPresence presence_;
    ui::Button button_;
    sigc::connection presence_changed_;
  };

} // namespace shelly::settings
