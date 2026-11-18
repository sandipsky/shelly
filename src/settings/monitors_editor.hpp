#pragma once

#include "settings/context.hpp"
#include "ui/components/row.hpp"
#include "ui/components/switch.hpp"

#include <giomm/listmodel.h>
#include <gtkmm/box.h>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::settings {

  // The monitors that show toasts or the OSD (NOT-02, OSD-01; docs/parity/notifications.md,
  // point 25): one row per connected monitor with a switch, then one row per selector in
  // the list that matches no connected monitor, marked "Not connected" (turning it off
  // drops it). Edits `key`, notification.monitors or osd.monitors.
  //
  // A list that chooses no connected monitor (empty, or only monitors not connected now)
  // means every monitor, so every switch shows on. Choosing every connected monitor with
  // nothing else in the list writes []. The last monitor left on cannot be turned off:
  // with none chosen every monitor would be used, the opposite of what was asked.
  //
  // Follows the store and monitor hotplug live; hidden while "shown only when" fails
  // (SET-11), like a setting row.
  class MonitorsEditor : public Gtk::Box {
  public:
    MonitorsEditor(Context& context, std::string key);
    ~MonitorsEditor() override;
    MonitorsEditor(const MonitorsEditor&) = delete;
    MonitorsEditor& operator=(const MonitorsEditor&) = delete;

  private:
    // One row: a connected monitor, or a selector that matches none.
    struct Entry {
      std::string id;          // The connector ("DP-1"), or the selector as the list has it.
      std::string description; // The monitor's make and model; "Not connected" for a selector.
      bool connected = false;

      bool operator==(const Entry&) const = default;
    };

    struct Line {
      std::string id;
      ui::Row* row = nullptr;       // Managed, a child of this box.
      ui::Switch* toggle = nullptr; // Managed, the row's control.
    };

    void schedule_refresh();
    void refresh();
    void rebuild(std::vector<Entry> entries);
    void toggled(const std::string& id, bool on);

    Context& context_;
    std::string key_;
    const config::Setting* setting_ = nullptr; // From the schema, which outlives everything.
    ui::Row header_;
    std::vector<Entry> entries_;
    std::vector<Line> lines_;
    Glib::RefPtr<Gio::ListModel> monitors_;
    bool updating_ = false;
    std::vector<sigc::connection> connections_;
    sigc::connection refresh_idle_;
  };

} // namespace shelly::settings
