#include "ui/widgets/notifications/notification_panel.hpp"

#include "core/clipboard.hpp"
#include "core/tokens.hpp"
#include "ui/components/accessible.hpp"
#include "ui/components/button.hpp"
#include "ui/components/chip.hpp"
#include "ui/components/empty_state.hpp"
#include "ui/notifications/notification_ui.hpp"

#include <format>
#include <glibmm/main.h>
#include <gtkmm/eventcontrollerkey.h>
#include <map>
#include <pango/pango.h>

namespace shelly::ui {

  namespace {

    using notifications::HistoryEntry;
    using notifications::Notification;

    // The relative times refresh this often while the panel is open (the reference's).
    constexpr unsigned int kClockSeconds = 15;
    // Collapsed text: two title lines, three body lines (docs/parity/notifications.md).
    constexpr int kTitleLines = 2;
    constexpr int kBodyLines = 3;
    // Action buttons per row.
    constexpr int kActionsPerRow = 3;

    // The date filter is kept while the shell runs, as in the reference.
    std::string& current_filter() {
      static std::string filter = "all";
      return filter;
    }

    std::int64_t wall_now_ms() { return g_get_real_time() / 1000; }

    // "today", "yesterday" or "older" by the local date it arrived; "" when unknown.
    std::string day_of(std::int64_t wall_ms) {
      if (wall_ms <= 0) {
        return {};
      }
      GDateTime* then = g_date_time_new_from_unix_local(wall_ms / 1000);
      GDateTime* now = g_date_time_new_now_local();
      GDateTime* yesterday = g_date_time_add_days(now, -1);
      const auto same_day = [](GDateTime* a, GDateTime* b) {
        return g_date_time_get_year(a) == g_date_time_get_year(b)
            && g_date_time_get_day_of_year(a) == g_date_time_get_day_of_year(b);
      };
      std::string day = same_day(then, now) ? "today" : (same_day(then, yesterday) ? "yesterday" : "older");
      g_date_time_unref(yesterday);
      g_date_time_unref(now);
      g_date_time_unref(then);
      return day;
    }

    bool ellipsized(Gtk::Label& label) {
      PangoLayout* layout = gtk_label_get_layout(label.gobj());
      return layout != nullptr && pango_layout_is_ellipsized(layout) != 0;
    }

    Gtk::Label* text_label(const std::string& text, const char* css_class, int lines) {
      auto* label = Gtk::make_managed<Gtk::Label>(text);
      label->add_css_class(css_class);
      label->set_xalign(0.0F);
      label->set_wrap(true);
      label->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
      label->set_max_width_chars(1); // Wrap at the panel's width.
      if (lines > 0) {
        label->set_lines(lines);
        label->set_ellipsize(Pango::EllipsizeMode::END);
      }
      return label;
    }

  } // namespace

  struct NotificationPanel::Item {
    std::string key;                          // The group's key, or "id:<n>".
    std::string name;                         // The application's display name.
    std::vector<const HistoryEntry*> entries; // Newest first.
  };

  NotificationPanel::NotificationPanel(services::NotificationService& notifications, config::Store& config)
      : Panel("Notifications"), notifications_(notifications), config_(config), dnd_label_("Do Not Disturb"),
        clear_(glyphs::glyph("trash"), "Clear all notifications"), list_(Gtk::Orientation::VERTICAL, tokens::space_2) {
    add_css_class("shelly-popup");
    add_css_class("shelly-notification-panel");

    // DESIGN.md: Do Not Disturb as a switch in the header, named so it does not read as
    // "notifications on" (docs/parity/notifications.md, point 15).
    dnd_label_.add_css_class("shelly-notification-dnd");
    add_header_control(dnd_label_);
    dnd_.set_tooltip_text("Do Not Disturb");
    set_labelled_by(dnd_, dnd_label_); // NFR-06
    dnd_.property_active().signal_changed().connect([this] {
      if (!updating_) {
        notifications_.set_dnd(dnd_.get_active());
      }
    });
    add_header_control(dnd_);
    clear_.add_css_class("destructive");
    clear_.signal_clicked().connect([this] { notifications_.clear_all(); });
    add_header_control(clear_);

    filter_.add_option("all", "All");
    filter_.add_option("today", "Today");
    filter_.add_option("yesterday", "Yesterday");
    filter_.add_option("older", "Older");
    filter_.set_selected(current_filter());
    filter_.signal_changed().connect([this](const std::string& id) {
      current_filter() = id;
      schedule_rebuild();
    });
    add(filter_);

    scroll_.set_child(list_);
    scroll_.set_propagate_natural_height(true);
    scroll_.set_max_content_height(tokens::notification_list_max_height);
    add(scroll_);
    empty_ =
        Gtk::make_managed<EmptyState>(glyphs::glyph("bell"), "No notifications", "Recent notifications show here.");
    add(*empty_);

    // Delete removes the topmost item, as the reference's history (point 17).
    const auto keys = Gtk::EventControllerKey::create();
    keys->signal_key_pressed().connect(
        [this](guint keyval, guint, Gdk::ModifierType) {
          if (keyval != GDK_KEY_Delete && keyval != GDK_KEY_KP_Delete) {
            return false;
          }
          const std::vector<Item> listed = items();
          if (!listed.empty()) {
            dismiss_item(listed.front());
          }
          return true;
        },
        false
    );
    add_controller(keys);

    connections_.push_back(notifications_.signal_history_changed().connect([this] { schedule_rebuild(); }));
    connections_.push_back(notifications_.signal_state().connect([this] { refresh_header(); }));
    connections_.push_back(config_.connect("notification.group_by_app", [this] { schedule_rebuild(); }));
    clock_ = Glib::signal_timeout().connect_seconds(
        [this] {
          schedule_rebuild();
          return true;
        },
        kClockSeconds
    );

    // NTW-01: opening the history is what makes notifications read.
    notifications_.set_history_shown(true);
    rebuild();
  }

  NotificationPanel::~NotificationPanel() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    clock_.disconnect();
    rebuild_idle_.disconnect();
    notifications_.set_history_shown(false);
  }

  void NotificationPanel::schedule_rebuild() {
    // Never during a click on the very button the rebuild would destroy.
    if (!rebuild_idle_.connected()) {
      rebuild_idle_ = Glib::signal_idle().connect([this] {
        rebuild();
        return false;
      });
    }
  }

  void NotificationPanel::refresh_header() {
    updating_ = true;
    dnd_.set_active(notifications_.dnd());
    updating_ = false;
    clear_.set_visible(!notifications_.manager().history().empty());
  }

  std::vector<NotificationPanel::Item> NotificationPanel::items() const {
    const std::string& filter = current_filter();
    const bool group = config_.snapshot().get_bool("notification.group_by_app");
    std::vector<Item> out;
    std::map<std::string, std::size_t> by_key;
    const std::deque<HistoryEntry>& history = notifications_.manager().history();
    for (auto it = history.rbegin(); it != history.rend(); ++it) {
      const HistoryEntry& entry = *it;
      if (filter != "all" && day_of(entry.notification.received_wall_ms) != filter) {
        continue;
      }
      std::string name = notifications_.display_name(entry.notification);
      std::string key = name;
      if (!group || key.find_first_not_of(" \t") == std::string::npos) {
        key = std::format("id:{}", entry.notification.id); // Alone in its group.
      }
      const auto found = by_key.find(key);
      if (found != by_key.end()) {
        out[found->second].entries.push_back(&entry);
        continue;
      }
      by_key.emplace(key, out.size());
      out.push_back(Item{key, std::move(name), {&entry}});
    }
    return out;
  }

  void NotificationPanel::rebuild() {
    refresh_header();
    while (Gtk::Widget* child = list_.get_first_child()) {
      list_.remove(*child);
    }
    const std::vector<Item> listed = items();
    std::erase_if(expanded_groups_, [&listed](const std::string& key) {
      return std::ranges::none_of(listed, [&key](const Item& item) {
        return item.key == key && item.entries.size() > 1;
      });
    });
    for (const Item& item : listed) {
      if (item.entries.size() == 1) {
        list_.append(*make_entry(*item.entries.front(), false, nullptr));
      } else {
        list_.append(*make_group(item));
      }
    }
    const bool none = listed.empty();
    scroll_.set_visible(!none);
    empty_->set_visible(none);
    if (none) {
      const bool any = !notifications_.manager().history().empty();
      empty_->set_title(any ? "Nothing here" : "No notifications");
      empty_->set_description(any ? "No notifications match this filter." : "Recent notifications show here.");
    }
  }

  Gtk::Widget* NotificationPanel::make_entry(const HistoryEntry& entry, bool child, const Item* group) {
    const Notification& n = entry.notification;
    const std::uint32_t id = n.id;
    const bool expanded = expanded_.contains(id);

    auto* card = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, tokens::space_1);
    card->add_css_class("shelly-notification-entry");
    if (child) {
      card->add_css_class("child");
    }

    auto* header = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    auto* slot = Gtk::make_managed<Gtk::Box>();
    slot->add_css_class("shelly-notification-icon");
    slot->set_overflow(Gtk::Overflow::HIDDEN);
    slot->set_valign(Gtk::Align::CENTER);
    slot->append(*notification_ui::make_icon(n, tokens::control_height));
    header->append(*slot);

    const std::string name = notifications_.display_name(n);
    const std::string when = clipboard::relative_time(n.received_wall_ms, wall_now_ms());
    auto* meta = Gtk::make_managed<Gtk::Label>(name.empty() ? when : std::format("{}  \xE2\x80\xA2  {}", name, when));
    meta->add_css_class("shelly-notification-meta");
    meta->set_xalign(0.0F);
    meta->set_hexpand(true);
    meta->set_ellipsize(Pango::EllipsizeMode::END);
    header->append(*meta);

    IconButton* expand = nullptr;
    if (group != nullptr) {
      // A collapsed group: its newest entry, with the group's count and controls.
      add_group_controls(*header, *group, false);
    } else {
      expand = Gtk::make_managed<IconButton>(
          expanded ? glyphs::glyph("chevron-up") : glyphs::glyph("chevron-down"), expanded ? "Collapse" : "Expand",
          IconButton::Size::Small
      );
      expand->set_visible(expanded);
      expand->signal_clicked().connect([this, id] {
        if (!expanded_.erase(id)) {
          expanded_.insert(id);
        }
        schedule_rebuild();
      });
      header->append(*expand);
      auto* dismiss = Gtk::make_managed<IconButton>(glyphs::glyph("trash"), "Dismiss", IconButton::Size::Small);
      dismiss->signal_clicked().connect([this, id] { notifications_.remove(id); });
      header->append(*dismiss);
    }
    card->append(*header);

    const std::string summary = notifications::trim_leading_blank_lines(n.summary);
    auto* title = text_label(
        summary.empty() ? std::string{"Untitled notification"} : summary, "shelly-notification-title",
        expanded ? 0 : kTitleLines
    );
    card->append(*title);
    const std::string body_text = notifications::trim_leading_blank_lines(n.body);
    Gtk::Label* body = nullptr;
    if (!body_text.empty()) {
      body = text_label(body_text, "shelly-notification-body", expanded ? 0 : kBodyLines);
      card->append(*body);
    }

    // Actions only while the notification's close is held back (expired with actions).
    if (notifications_.manager().has_pending_close(id)) {
      auto* actions = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, tokens::space_1);
      actions->add_css_class("shelly-notification-actions");
      Gtk::Box* row = nullptr;
      int count = 0;
      for (std::size_t i = 0; i + 1 < n.actions.size(); i += 2) {
        const std::string& key = n.actions[i];
        if (key == notifications::kInlineReplyAction) {
          continue; // A reply cannot be sent from history.
        }
        std::string label = n.actions[i + 1];
        if (key == notifications::kDefaultAction && label == "Action") {
          label = "Open";
        }
        if (count % kActionsPerRow == 0) {
          row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_1);
          row->set_homogeneous(true);
          actions->append(*row);
        }
        auto* button = Gtk::make_managed<Button>(label);
        button->set_hexpand(true);
        button->signal_clicked().connect([this, id, key] {
          notifications_.invoke(id, key, notification_ui::activation_token());
        });
        row->append(*button);
        ++count;
      }
      if (count > 0) {
        card->append(*actions);
      }
    }

    // The chevron shows once the layout says the text was cut.
    if (expand != nullptr && !expanded) {
      card->add_tick_callback([expand, title, body](const Glib::RefPtr<Gdk::FrameClock>&) {
        expand->set_visible(ellipsized(*title) || (body != nullptr && ellipsized(*body)));
        return false;
      });
    }
    return card;
  }

  // The count, then the group's open or close and dismiss, at the end of a header row.
  void NotificationPanel::add_group_controls(Gtk::Box& header, const Item& item, bool open) {
    std::vector<std::uint32_t> ids;
    for (const HistoryEntry* entry : item.entries) {
      ids.push_back(entry->notification.id);
    }
    auto* chip = Gtk::make_managed<Chip>(std::format("{}", ids.size()));
    chip->set_valign(Gtk::Align::CENTER);
    header.append(*chip);
    auto* toggle = Gtk::make_managed<IconButton>(
        open ? glyphs::glyph("chevron-up") : glyphs::glyph("chevron-down"), open ? "Collapse group" : "Expand group",
        IconButton::Size::Small
    );
    toggle->signal_clicked().connect([this, key = item.key] {
      if (!expanded_groups_.erase(key)) {
        expanded_groups_.insert(key);
      }
      schedule_rebuild();
    });
    header.append(*toggle);
    auto* dismiss = Gtk::make_managed<IconButton>(glyphs::glyph("trash"), "Dismiss group", IconButton::Size::Small);
    dismiss->signal_clicked().connect([this, ids] { dismiss_ids(ids); });
    header.append(*dismiss);
  }

  Gtk::Widget* NotificationPanel::make_group(const Item& item) {
    if (!expanded_groups_.contains(item.key)) {
      return make_entry(*item.entries.front(), false, &item);
    }
    auto* column = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, tokens::space_2);
    auto* header_card = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    header_card->add_css_class("shelly-notification-entry");
    header_card->add_css_class("group-header");
    auto* header = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    auto* slot = Gtk::make_managed<Gtk::Box>();
    slot->add_css_class("shelly-notification-icon");
    slot->set_overflow(Gtk::Overflow::HIDDEN);
    slot->set_valign(Gtk::Align::CENTER);
    slot->append(*notification_ui::make_icon(item.entries.front()->notification, tokens::control_height));
    header->append(*slot);
    auto* name = Gtk::make_managed<Gtk::Label>(item.name);
    name->add_css_class("shelly-notification-title");
    name->set_xalign(0.0F);
    name->set_hexpand(true);
    name->set_ellipsize(Pango::EllipsizeMode::END);
    header->append(*name);
    add_group_controls(*header, item, true);
    header_card->append(*header);
    column->append(*header_card);
    for (const HistoryEntry* entry : item.entries) {
      column->append(*make_entry(*entry, true, nullptr));
    }
    return column;
  }

  void NotificationPanel::dismiss_ids(const std::vector<std::uint32_t>& ids) {
    // Ids first: each removal changes the history the entries live in.
    for (const std::uint32_t id : ids) {
      notifications_.remove(id);
    }
  }

  void NotificationPanel::dismiss_item(const Item& item) {
    std::vector<std::uint32_t> ids;
    for (const HistoryEntry* entry : item.entries) {
      ids.push_back(entry->notification.id);
    }
    dismiss_ids(ids);
  }

} // namespace shelly::ui
