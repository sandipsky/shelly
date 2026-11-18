#pragma once

#include "core/config/store.hpp"
#include "services/notification_service.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/panel.hpp"
#include "ui/components/scroll_area.hpp"
#include "ui/components/segmented.hpp"
#include "ui/components/switch.hpp"

#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <set>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::ui {

  class EmptyState;

  // The notification history as a panel near its widget (NTW-02, NOT-03;
  // docs/parity/notifications.md, "History panel"): the reference's history view.
  //
  //   header       "Notifications", Do Not Disturb, Clear all
  //   filter       All, Today, Yesterday, Older
  //   list         newest first; grouped by application when group_by_app is on, a
  //                group collapsed to its newest entry with a count, or opened
  //   entry        icon, "App • 5 min ago", expand, dismiss; title; body; the actions
  //                of a notification that expired with them
  //   empty        "No notifications", or nothing in this filter
  //
  // While it is open the history counts as seen. Delete removes the topmost item.
  class NotificationPanel : public Panel {
  public:
    NotificationPanel(services::NotificationService& notifications, config::Store& config);
    ~NotificationPanel() override;
    NotificationPanel(const NotificationPanel&) = delete;
    NotificationPanel& operator=(const NotificationPanel&) = delete;

  private:
    struct Item; // A group or a single entry, as listed.

    void schedule_rebuild();
    void rebuild();
    [[nodiscard]] std::vector<Item> items() const;
    // An entry; `group` makes it stand for a collapsed group.
    Gtk::Widget* make_entry(const notifications::HistoryEntry& entry, bool child, const Item* group);
    Gtk::Widget* make_group(const Item& item);
    void add_group_controls(Gtk::Box& header, const Item& item, bool open);
    void dismiss_ids(const std::vector<std::uint32_t>& ids);
    void dismiss_item(const Item& item);
    void refresh_header();

    services::NotificationService& notifications_;
    config::Store& config_;

    Gtk::Label dnd_label_;
    Switch dnd_;
    IconButton clear_;
    bool updating_ = false;

    Segmented filter_;
    ScrollArea scroll_;
    Gtk::Box list_;
    EmptyState* empty_ = nullptr;

    std::set<std::uint32_t> expanded_;      // Entries showing all their text.
    std::set<std::string> expanded_groups_; // Groups showing every entry.

    sigc::connection rebuild_idle_;
    sigc::connection clock_;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::ui
