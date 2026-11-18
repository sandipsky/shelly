#include "settings/monitor_folders_editor.hpp"

#include "core/config/snapshot.hpp"
#include "core/glyphs.hpp"
#include "core/tokens.hpp"
#include "core/wallpaper.hpp"

#include <algorithm>
#include <format>
#include <gdkmm/display.h>
#include <gdkmm/monitor.h>
#include <giomm/file.h>
#include <glibmm/main.h>
#include <glibmm/miscutils.h>
#include <gtk/gtk.h>
#include <gtkmm/filedialog.h>
#include <gtkmm/window.h>

namespace shelly::settings {

  namespace {

    constexpr const char* kFamily = "wallpaper.monitor";
    constexpr const char* kPerMonitorKey = "wallpaper.per_monitor_directories";
    constexpr const char* kNotConnected = "Not connected";

    std::string describe(const Glib::RefPtr<Gdk::Monitor>& monitor) {
      std::string description = monitor->get_description().raw();
      if (!description.empty()) {
        return description;
      }
      return (monitor->get_manufacturer() + " " + monitor->get_model()).raw();
    }

  } // namespace

  MonitorFoldersEditor::MonitorFoldersEditor(Context& context)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 0), context_(context) {
    add_css_class("shelly-settings-monitor-folders");
    const auto on_change = [this] { schedule_refresh(); };
    connections_.push_back(context_.store.connect(kFamily, on_change));
    connections_.push_back(context_.store.connect(kPerMonitorKey, on_change));
    if (const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default()) {
      monitors_ = display->get_monitors();
      // MON-01: plugging a monitor in or out adds or removes its row.
      connections_.push_back(monitors_->signal_items_changed().connect([this](guint, guint, guint) {
        schedule_refresh();
      }));
    }
    refresh();
  }

  MonitorFoldersEditor::~MonitorFoldersEditor() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    refresh_idle_.disconnect();
  }

  void MonitorFoldersEditor::schedule_refresh() {
    if (!refresh_idle_.connected()) {
      refresh_idle_ = Glib::signal_idle().connect([this] {
        refresh();
        return false;
      });
    }
  }

  void MonitorFoldersEditor::refresh() {
    const config::Snapshot& snapshot = context_.store.snapshot();
    set_visible(snapshot.get_bool(kPerMonitorKey)); // SET-11: shown only while on.

    std::vector<Entry> entries;
    if (monitors_) {
      for (guint i = 0; i < monitors_->get_n_items(); ++i) {
        const auto monitor = std::dynamic_pointer_cast<Gdk::Monitor>(monitors_->get_object(i));
        const std::string connector = monitor ? monitor->get_connector().raw() : std::string{};
        // A table name must be a TOML bare key; a connector that is not cannot have one.
        if (connector.empty()
            || !config::is_member_name(connector)
            || std::ranges::find(entries, connector, &Entry::name) != entries.end()) {
          continue;
        }
        entries.push_back(Entry{connector, describe(monitor)});
      }
    }
    for (const config::Member& member : snapshot.members(kFamily)) {
      if (std::ranges::find(entries, member.name, &Entry::name) == entries.end()) {
        entries.push_back(Entry{member.name, kNotConnected});
      }
    }
    if (entries != entries_) {
      rebuild(std::move(entries));
    }

    // The values, also when the rows stay.
    for (const Line& line : lines_) {
      std::string folder;
      for (const config::Member& member : snapshot.members(kFamily)) {
        if (member.name == line.name) {
          folder = member.get_string("directory");
          break;
        }
      }
      if (line.field->text().raw() != folder) {
        line.field->set_text(folder);
      }
    }
  }

  void MonitorFoldersEditor::rebuild(std::vector<Entry> entries) {
    while (Gtk::Widget* child = get_first_child()) {
      remove(*child);
    }
    lines_.clear();
    entries_ = std::move(entries);
    for (const Entry& entry : entries_) {
      auto* row = Gtk::make_managed<ui::Row>(entry.name, entry.description);
      row->add_css_class("shelly-settings-row");
      auto* controls = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
      auto* field = Gtk::make_managed<ui::TextField>();
      field->set_size_request(tokens::field_width, -1);
      field->set_placeholder("Wallpaper folder");
      gtk_accessible_update_property(
          GTK_ACCESSIBLE(field->gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL,
          std::format("Wallpaper folder of {}", entry.name).c_str(), -1
      );
      const std::string name = entry.name;
      field->signal_committed().connect([this, name](const Glib::ustring& text) { write(name, text.raw()); });
      auto* browse = Gtk::make_managed<ui::IconButton>(
          glyphs::glyph("folder-open"), std::format("Choose the wallpaper folder of {}", entry.name)
      );
      browse->signal_clicked().connect([this, name] { choose(name); });
      controls->append(*field);
      controls->append(*browse);
      row->set_control(*controls);
      append(*row);
      lines_.push_back(Line{entry.name, field});
    }
  }

  void MonitorFoldersEditor::write(const std::string& name, const std::string& folder) {
    const std::string member = std::format("{}.{}", kFamily, name);
    if (folder.empty()) {
      // Back to the wallpaper folder: the table goes (D176).
      context_.store.reset(member);
      return;
    }
    context_.store.set(member + ".directory", config::Value{folder});
  }

  void MonitorFoldersEditor::choose(const std::string& name) {
    auto* window = dynamic_cast<Gtk::Window*>(get_root());
    auto dialog = Gtk::FileDialog::create();
    dialog->set_title(std::format("Wallpaper folder of {}", name));
    dialog->set_modal(true);
    dialog->set_initial_folder(Gio::File::create_for_path(wallpaper::pictures_folder().string()));
    std::weak_ptr<int> alive = alive_;
    const auto finish = [this, alive, dialog, name](const Glib::RefPtr<Gio::AsyncResult>& result) {
      try {
        const Glib::RefPtr<Gio::File> folder = dialog->select_folder_finish(result);
        if (!alive.expired() && folder && !folder->get_path().empty()) {
          write(name, folder->get_path());
        }
      } catch (const Glib::Error&) {
        // Cancelled, or nothing chosen.
      }
    };
    if (window != nullptr) {
      dialog->select_folder(*window, finish);
    } else {
      dialog->select_folder(finish);
    }
  }

} // namespace shelly::settings
