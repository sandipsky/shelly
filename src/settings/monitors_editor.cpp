#include "settings/monitors_editor.hpp"

#include "core/config/snapshot.hpp"
#include "core/glyphs.hpp"
#include "ui/components/icon.hpp"

#include <algorithm>
#include <gdkmm/display.h>
#include <gdkmm/monitor.h>
#include <glibmm/main.h>
#include <gtk/gtk.h>

namespace shelly::settings {

  namespace {

    constexpr const char* kNotConnected = "Not connected";
    constexpr const char* kLastOn = "The last monitor left on: with none chosen, every monitor is used.";

    struct Connected {
      std::string connector;
      std::string description;
    };

    // "Dell Inc. DELL U2720Q (DP-1)" as the compositor describes it, else make and model.
    std::string describe(const Glib::RefPtr<Gdk::Monitor>& monitor) {
      std::string description = monitor->get_description().raw();
      if (!description.empty()) {
        return description;
      }
      const std::string make = monitor->get_manufacturer().raw();
      const std::string model = monitor->get_model().raw();
      if (!make.empty() && !model.empty()) {
        return make + " " + model;
      }
      return make.empty() ? model : make;
    }

    // The connected monitors in the display's order. One without a connector name cannot
    // be chosen in the list, so it is left out.
    std::vector<Connected> connected_monitors(const Glib::RefPtr<Gio::ListModel>& monitors) {
      std::vector<Connected> out;
      if (!monitors) {
        return out;
      }
      for (guint i = 0; i < monitors->get_n_items(); ++i) {
        const auto monitor = std::dynamic_pointer_cast<Gdk::Monitor>(monitors->get_object(i));
        if (!monitor) {
          continue;
        }
        std::string connector = monitor->get_connector().raw();
        if (connector.empty() || std::ranges::find(out, connector, &Connected::connector) != out.end()) {
          continue;
        }
        out.push_back(Connected{std::move(connector), describe(monitor)});
      }
      return out;
    }

    bool list_has(const std::vector<std::string>& list, const std::string& item) {
      return std::ranges::find(list, item) != list.end();
    }

  } // namespace

  MonitorsEditor::MonitorsEditor(Context& context, std::string key)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 0), context_(context), key_(std::move(key)),
        setting_(config::Schema::instance().find(key_)),
        header_(setting_ != nullptr ? setting_->label : key_, setting_ != nullptr ? setting_->description : "") {
    add_css_class("shelly-settings-monitors");
    append(header_);

    const auto on_change = [this] { schedule_refresh(); };
    connections_.push_back(context_.store.connect(key_, on_change));
    if (setting_ != nullptr) {
      for (const std::optional<config::Condition>* condition : {&setting_->visible_when, &setting_->enabled_when}) {
        if (condition->has_value()) {
          connections_.push_back(context_.store.connect((*condition)->key, on_change));
        }
      }
    }
    if (const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default()) {
      monitors_ = display->get_monitors();
      // MON-01: plugging a monitor in or out adds or removes its row.
      connections_.push_back(monitors_->signal_items_changed().connect([this](guint, guint, guint) {
        schedule_refresh();
      }));
    }
    refresh();
  }

  MonitorsEditor::~MonitorsEditor() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    refresh_idle_.disconnect();
  }

  // Changes arrive while a switch is still emitting its own; rebuilding then would destroy
  // it under its handler. One refresh once the main loop is idle covers them all.
  void MonitorsEditor::schedule_refresh() {
    if (!refresh_idle_.connected()) {
      refresh_idle_ = Glib::signal_idle().connect([this] {
        refresh();
        return false;
      });
    }
  }

  void MonitorsEditor::refresh() {
    refresh_idle_.disconnect();
    const config::Snapshot& snapshot = context_.store.snapshot();

    // SET-11, as SettingRow does it: hidden while following the focused output.
    bool enabled = true;
    std::string reason;
    if (setting_ != nullptr) {
      if (setting_->visible_when) {
        set_visible(snapshot.holds(*setting_->visible_when));
      }
      if (setting_->enabled_when && !snapshot.holds(*setting_->enabled_when)) {
        enabled = false;
        reason = setting_->enabled_when->reason;
      }
    }

    const config::StringList& list = snapshot.get_list(key_);
    const std::vector<Connected> monitors = connected_monitors(monitors_);
    const auto is_connected = [&monitors](const std::string& id) {
      return std::ranges::find(monitors, id, &Connected::connector) != monitors.end();
    };

    std::vector<Entry> entries;
    for (const Connected& monitor : monitors) {
      entries.push_back(Entry{monitor.connector, monitor.description, true});
    }
    for (const std::string& selector : list) {
      if (!is_connected(selector)) {
        entries.push_back(Entry{selector, kNotConnected, false});
      }
    }
    if (entries != entries_) {
      rebuild(std::move(entries));
    }

    // Nothing connected chosen: every monitor is used (docs/parity/notifications.md).
    const bool every = std::ranges::none_of(list, is_connected);
    const auto is_on = [&](const Entry& entry) { return !entry.connected || every || list_has(list, entry.id); };
    const auto connected_on =
        std::ranges::count_if(entries_, [&](const Entry& entry) { return entry.connected && is_on(entry); });

    updating_ = true;
    for (std::size_t i = 0; i < lines_.size(); ++i) {
      const Entry& entry = entries_[i];
      const Line& line = lines_[i];
      const bool on = is_on(entry);
      line.toggle->set_active(on);
      line.row->set_enabled(enabled);
      line.row->set_note(reason);
      if (enabled && entry.connected && on && connected_on == 1) {
        line.toggle->set_sensitive(false);
        line.row->set_note(kLastOn);
      }
    }
    updating_ = false;
    header_.set_enabled(enabled);
    header_.set_note(reason);
  }

  void MonitorsEditor::rebuild(std::vector<Entry> entries) {
    // Keep the keyboard where it was (NFR-06): a monitor going away, or a selector turned
    // off, must not drop the focus out of the list.
    bool had_focus = false;
    std::string focused_id;
    std::size_t focused_index = 0;
    for (std::size_t i = 0; i < lines_.size(); ++i) {
      if (lines_[i].toggle->is_focus()) {
        had_focus = true;
        focused_id = lines_[i].id;
        focused_index = i;
      }
    }

    for (const Line& line : lines_) {
      remove(*line.row);
    }
    lines_.clear();
    entries_ = std::move(entries);

    for (const Entry& entry : entries_) {
      auto* row = Gtk::make_managed<ui::Row>(entry.id, entry.description);
      row->add_css_class("shelly-settings-row");
      row->set_leading(*Gtk::make_managed<ui::Icon>(
          entry.connected ? glyphs::glyph("device-desktop") : glyphs::glyph("device-desktop-off"), ui::IconSize::Panel
      ));
      auto* toggle = Gtk::make_managed<ui::Switch>();
      gtk_accessible_update_property(
          GTK_ACCESSIBLE(toggle->gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, entry.id.c_str(), -1
      );
      toggle->property_active().signal_changed().connect([this, toggle, id = entry.id] {
        if (!updating_) {
          toggled(id, toggle->get_active());
        }
      });
      row->set_control(*toggle);
      append(*row);
      lines_.push_back(Line{entry.id, row, toggle});
    }

    if (had_focus && !lines_.empty()) {
      const auto same = std::ranges::find(lines_, focused_id, &Line::id);
      const Line& target = same != lines_.end() ? *same : lines_[std::min(focused_index, lines_.size() - 1)];
      target.toggle->grab_focus();
    }
  }

  void MonitorsEditor::toggled(const std::string& id, bool on) {
    const config::StringList& list = context_.store.snapshot().get_list(key_);
    std::vector<std::string> connectors;
    for (Connected& monitor : connected_monitors(monitors_)) {
      connectors.push_back(std::move(monitor.connector));
    }
    const auto is_connected = [&connectors](const std::string& item) { return list_has(connectors, item); };

    // Every monitor is used now: spell that out as the connected ones, keeping the
    // selectors of monitors that are not connected, before changing one.
    config::StringList next = list;
    if (std::ranges::none_of(list, is_connected)) {
      for (const std::string& connector : connectors) {
        if (!list_has(next, connector)) {
          next.push_back(connector);
        }
      }
    }
    if (on) {
      if (!list_has(next, id)) {
        next.push_back(id);
      }
    } else {
      std::erase(next, id);
    }

    // No connected monitor left would mean every monitor: refused, as the switch is.
    if (!on && !connectors.empty() && std::ranges::none_of(next, is_connected)) {
      schedule_refresh();
      return;
    }
    // Every monitor, and nothing else: the empty list says that and follows hotplug.
    if (std::ranges::all_of(connectors, [&next](const std::string& c) { return list_has(next, c); })
        && std::ranges::all_of(next, is_connected)) {
      next.clear();
    }

    if (next == list || !context_.store.set(key_, config::Value{std::move(next)})) {
      schedule_refresh(); // Nothing to write, or refused: show what is really in effect.
    }
  }

} // namespace shelly::settings
