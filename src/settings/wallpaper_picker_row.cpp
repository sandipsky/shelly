#include "settings/wallpaper_picker_row.hpp"

#include "core/glyphs.hpp"
#include "core/log.hpp"

#include <filesystem>
#include <glibmm/spawn.h>
#include <string>
#include <system_error>
#include <vector>

namespace shelly::settings {

  namespace {

    constexpr log::Domain kLog{"settings"};

    // The shell's executable: the one next to this binary when there is one (a build tree,
    // or a prefix that is not on PATH), otherwise whatever PATH finds.
    std::string shell_program() {
      std::error_code error;
      const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", error);
      if (!error) {
        const std::filesystem::path sibling = self.parent_path() / "shelly";
        if (std::filesystem::exists(sibling, error)) {
          return sibling.string();
        }
      }
      return "shelly";
    }

  } // namespace

  WallpaperPickerRow::WallpaperPickerRow()
      : ui::Row("Wallpaper picker", "Choose the wallpaper from the folder's images."),
        button_("Open picker", ui::Button::Variant::Default, glyphs::glyph("library-photo")) {
    add_css_class("shelly-settings-row");
    button_.signal_clicked().connect([this] { open_picker(); });
    set_control(button_);
    presence_changed_ = presence_.signal_changed().connect([this] { refresh(); });
    refresh();
  }

  WallpaperPickerRow::~WallpaperPickerRow() { presence_changed_.disconnect(); }

  void WallpaperPickerRow::refresh() {
    // Until the bus has answered, the button is offered; a click then simply finds out.
    const bool running = presence_.running().value_or(true);
    set_enabled(running);
    set_note(running ? Glib::ustring{} : Glib::ustring{"Shelly is not running: the picker is part of the shell."});
  }

  void WallpaperPickerRow::open_picker() {
    const std::vector<std::string> argv = {shell_program(), "msg", "wallpaper", "toggle"};
    try {
      Glib::spawn_async("", argv, Glib::SpawnFlags::SEARCH_PATH);
    } catch (const Glib::Error& error) {
      kLog.warning("cannot ask the shell for the wallpaper picker: {}", std::string{error.what()});
    }
  }

} // namespace shelly::settings
