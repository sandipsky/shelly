#pragma once

#include "settings/context.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/row.hpp"
#include "ui/components/text_field.hpp"

#include <giomm/listmodel.h>
#include <gtkmm/box.h>
#include <memory>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::settings {

  // The per-monitor wallpaper folders (WALL-02; docs/parity/wallpaper.md): one row per
  // connected monitor with a folder field and a folder button, editing
  // wallpaper.monitor.<connector>.directory, then one row per [wallpaper.monitor.<name>]
  // in the file that names no connected monitor, marked "Not connected". An empty field
  // removes the monitor's table, so it uses the wallpaper folder.
  //
  // Shown only while per-monitor folders are on (SET-11). Follows the store and monitor
  // hot-plug live.
  class MonitorFoldersEditor : public Gtk::Box {
  public:
    explicit MonitorFoldersEditor(Context& context);
    ~MonitorFoldersEditor() override;
    MonitorFoldersEditor(const MonitorFoldersEditor&) = delete;
    MonitorFoldersEditor& operator=(const MonitorFoldersEditor&) = delete;

  private:
    struct Entry {
      std::string name;        // The connector, or the table's name.
      std::string description; // The monitor's make and model; "Not connected".

      bool operator==(const Entry&) const = default;
    };

    struct Line {
      std::string name;
      ui::TextField* field = nullptr; // Managed, inside the row.
    };

    void schedule_refresh();
    void refresh();
    void rebuild(std::vector<Entry> entries);
    void write(const std::string& name, const std::string& folder);
    void choose(const std::string& name);

    Context& context_;
    std::vector<Entry> entries_;
    std::vector<Line> lines_;
    Glib::RefPtr<Gio::ListModel> monitors_;
    std::vector<sigc::connection> connections_;
    sigc::connection refresh_idle_;
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
  };

} // namespace shelly::settings
