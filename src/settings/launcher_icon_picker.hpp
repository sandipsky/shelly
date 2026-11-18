#pragma once

#include "settings/context.hpp"
#include "ui/components/button.hpp"
#include "ui/components/icon_button.hpp"

#include <gtkmm/box.h>
#include <gtkmm/grid.h>
#include <gtkmm/label.h>
#include <gtkmm/togglebutton.h>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::settings {

  // LW-02 on the Launcher sub-page: the launcher widget's icon. One of a curated set of
  // Tabler glyphs (docs/parity/launcher.md, point 8; the default, "search", first), one of
  // the SVGs bundled in data/icons/launcher/, or an SVG file of the user's own, chosen
  // with "Choose SVG file…". Writes widget.launcher.icon; shown only while Display
  // includes the icon (LW-01).
  class LauncherIconPicker : public Gtk::Box {
  public:
    explicit LauncherIconPicker(Context& context);
    ~LauncherIconPicker() override;
    LauncherIconPicker(const LauncherIconPicker&) = delete;
    LauncherIconPicker& operator=(const LauncherIconPicker&) = delete;

  private:
    struct Choice {
      std::string value; // As widget.launcher.icon stores it; "" is the default.
      Gtk::ToggleButton* button;
    };

    void refresh();
    void choose_file();

    Context& context_;
    Gtk::Label label_;
    Gtk::Label description_;
    Gtk::Grid choices_;
    std::vector<Choice> options_;
    Gtk::Box file_row_;
    ui::Button choose_;
    Gtk::Label file_;
    ui::IconButton reset_;
    bool updating_ = false;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::settings
