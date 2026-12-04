#include "settings/widget_editor.hpp"

#include "core/config/snapshot.hpp"
#include "core/glyphs.hpp"
#include "core/tokens.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/tooltip.hpp"

#include <algorithm>
#include <format>
#include <glibmm/main.h>
#include <gtkmm/label.h>

namespace shelly::settings {

  namespace {

    using glyphs::glyph;

    struct WidgetGlyph {
      std::string_view id;
      glyphs::Glyph glyph;
    };

    // Each widget's glyph in the editor: the reference's choice for the same widget in its
    // own editor (DS-32), resolved to Tabler names (src/shell/settings/widget_settings_registry.cpp,
    // lib/render/text/glyph_registry.cpp). Network shows "wifi" where the reference's
    // "wifi-off" would read as "Wi-Fi is off". CPU, RAM, GPU and Disk show what they show
    // on the bar: a chip, a memory module, a graphics card and a storage drum (SYS-07).
    constexpr WidgetGlyph kWidgetGlyphs[] = {
        {"launcher", glyph("search")},
        {"workspaces", glyph("layout-grid")},
        {"active_window", glyph("app-window")},
        {"clock", glyph("clock")},
        {"weather", glyph("cloud")},
        {"cpu", glyph("cpu")},
        {"ram", glyph("memory")},
        {"gpu", glyph("gpu")},
        {"disk", glyph("database")},
        {"wallpaper", glyph("library-photo")},
        {"clipboard", glyph("clipboard")},
        {"network", glyph("wifi")},
        {"bluetooth", glyph("bluetooth")},
        {"audio", glyph("volume")},
        {"battery", glyph("battery-4")},
        {"notifications", glyph("bell")},
        {"session", glyph("power")},
    };

    glyphs::Glyph widget_glyph(std::string_view id) {
      for (const WidgetGlyph& entry : kWidgetGlyphs) {
        if (entry.id == id) {
          return entry.glyph;
        }
      }
      return glyph("app-window");
    }

    // SET-31: a gear only for widgets that have settings, and only once they exist.
    bool has_settings(const config::WidgetInfo& widget) {
      return std::ranges::any_of(config::Schema::instance().settings(), [&widget](const config::Setting& setting) {
        return setting.page == config::Page::Bar
            && setting.subpage == widget.name
            && setting.is_built()
            && setting.control != config::Control::Custom;
      });
    }

    std::string visible_key(std::string_view id) { return std::format("widget.{}.visible", id); }

    constexpr std::array<config::Lane, 3> kLanes = {config::Lane::Start, config::Lane::Center, config::Lane::End};

  } // namespace

  WidgetEditor::WidgetEditor(Context& context) : Gtk::Box(Gtk::Orientation::VERTICAL, 0), context_(context) {
    add_css_class("shelly-settings-widget-editor");

    // Start, Center and End one under the other. Side by side, as wide as a page may be
    // (720 px), each lane would cut widget names short.
    auto* lanes = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, tokens::space_3);
    for (std::size_t index = 0; index < kLanes.size(); ++index) {
      const config::Lane lane = kLanes[index];
      auto* card = Gtk::make_managed<ui::Card>(std::string{config::lane_title(lane)});
      card->add_css_class("shelly-settings-lane");
      auto* list = Gtk::make_managed<ui::ReorderableList>();
      list->set_group("bar-lanes"); // Rows move between the three lists (SET-32).
      list->set_placeholder("Drop a widget here");
      list->signal_changed().connect([this] { schedule_commit(); });
      list->signal_move_to_neighbor().connect([this, index](const std::string& id, int direction) {
        move_to_neighbor(index, id, direction);
      });
      card->add(*list);
      lanes->append(*card);
      lanes_[index] = LaneView{lane, card, list};
    }
    append(*lanes);

    for (const config::Lane lane : kLanes) {
      connections_.push_back(context_.store.connect(config::lane_key(lane), [this] { rebuild_if_changed(); }));
    }
    for (const config::WidgetInfo& widget : config::kWidgets) {
      connections_.push_back(context_.store.connect(visible_key(widget.id), [this, &widget] {
        refresh_visibility(widget);
      }));
    }
    connections_.push_back(context_.availability.signal_changed().connect([this] { refresh_hints(); }));
    rebuild();
  }

  WidgetEditor::~WidgetEditor() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    // A move made just before the window closed is still written.
    if (commit_idle_.connected()) {
      commit_idle_.disconnect();
      commit();
    }
  }

  Gtk::Widget* WidgetEditor::row_for(std::string_view key) const {
    for (const LaneView& lane : lanes_) {
      if (config::lane_key(lane.lane) == key) {
        return &lane.card->body();
      }
    }
    for (const config::WidgetInfo& widget : config::kWidgets) {
      if (visible_key(widget.id) == key) {
        for (const LaneView& lane : lanes_) {
          if (Gtk::Widget* row = lane.list->row_widget(std::string{widget.id})) {
            return row;
          }
        }
      }
    }
    return nullptr;
  }

  void WidgetEditor::rebuild() {
    const config::Snapshot& snapshot = context_.store.snapshot();
    rows_.clear();
    for (const LaneView& lane : lanes_) {
      lane.list->remove_all_rows();
      for (const std::string& id : snapshot.get_list(config::lane_key(lane.lane))) {
        if (const config::WidgetInfo* widget = config::find_widget(id)) {
          lane.list->append_row(id, make_row(*widget));
          refresh_visibility(*widget);
        }
      }
    }
    refresh_hints();
  }

  // A change from elsewhere (a hand edit, a reset) rebuilds the lists. Our own writes
  // come back here too, and then the lists already show them.
  void WidgetEditor::rebuild_if_changed() {
    const config::Snapshot& snapshot = context_.store.snapshot();
    const bool differs = std::ranges::any_of(lanes_, [&snapshot](const LaneView& lane) {
      return lane.list->ids() != snapshot.get_list(config::lane_key(lane.lane));
    });
    if (differs && !commit_idle_.connected()) {
      rebuild();
    }
  }

  Gtk::Widget& WidgetEditor::make_row(const config::WidgetInfo& widget) {
    auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    row->add_css_class("shelly-settings-widget-row");

    auto* body = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    body->set_hexpand(true);
    body->append(*Gtk::make_managed<ui::Icon>(widget_glyph(widget.id), ui::IconSize::Panel));

    auto* text = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    text->set_valign(Gtk::Align::CENTER);
    text->set_hexpand(true);
    auto* name = Gtk::make_managed<Gtk::Label>(std::string{widget.name});
    name->set_xalign(0.0F);
    name->set_ellipsize(Pango::EllipsizeMode::END);
    text->append(*name);
    Gtk::Label* availability_hint = nullptr;
    if (!widget.is_built()) {
      // WGT-03: the widget cannot show anything yet.
      auto* hint = Gtk::make_managed<Gtk::Label>("Not available yet");
      hint->add_css_class("shelly-settings-widget-hint");
      hint->set_xalign(0.0F);
      hint->set_ellipsize(Pango::EllipsizeMode::END);
      ui::set_tooltip(*hint, std::format("{} arrives with milestone M{}.", widget.name, widget.milestone));
      text->append(*hint);
    } else {
      // WGT-03: built, but nothing to show on this system (no adapter, no place).
      availability_hint = Gtk::make_managed<Gtk::Label>();
      availability_hint->add_css_class("shelly-settings-widget-hint");
      availability_hint->set_xalign(0.0F);
      availability_hint->set_ellipsize(Pango::EllipsizeMode::END);
      availability_hint->set_visible(false);
      text->append(*availability_hint);
    }
    body->append(*text);
    row->append(*body);

    RowView view{body, nullptr, nullptr, availability_hint};
    if (has_settings(widget)) {
      view.gear = Gtk::make_managed<ui::IconButton>(
          glyph("settings"), std::format("Configure {}", widget.name), ui::IconButton::Size::Small
      );
      view.gear->signal_clicked().connect([this, &widget] {
        context_.navigate(Location{config::Page::Bar, std::string{widget.name}});
      });
      row->append(*view.gear);
    }

    view.eye = Gtk::make_managed<ui::IconButton>(glyph("eye"), "Hide from bar", ui::IconButton::Size::Small);
    view.eye->signal_clicked().connect([this, &widget] {
      const std::string key = visible_key(widget.id);
      context_.store.set(key, !context_.store.snapshot().get_bool(key));
    });
    row->append(*view.eye);

    rows_.insert_or_assign(std::string{widget.id}, view);
    return *row;
  }

  void WidgetEditor::refresh_hints() {
    for (const auto& [id, view] : rows_) {
      if (view.hint == nullptr) {
        continue;
      }
      const std::optional<std::string> reason = context_.availability.reason(id);
      view.hint->set_text(reason.value_or(""));
      view.hint->set_visible(reason.has_value());
      if (reason) {
        ui::set_tooltip(*view.hint, *reason);
      }
    }
  }

  void WidgetEditor::refresh_visibility(const config::WidgetInfo& widget) {
    const auto found = rows_.find(widget.id);
    if (found == rows_.end()) {
      return;
    }
    const RowView& view = found->second;
    const bool shown = context_.store.snapshot().get_bool(visible_key(widget.id));
    // SET-33, SET-35.
    view.eye->set_glyph(shown ? glyph("eye") : glyph("eye-off"));
    view.eye->set_name_text(shown ? "Hide from bar" : "Show on bar");
    for (Gtk::Widget* part : {view.body, static_cast<Gtk::Widget*>(view.gear)}) {
      if (part == nullptr) {
        continue;
      }
      if (shown) {
        part->remove_css_class("shelly-settings-dimmed");
      } else {
        part->add_css_class("shelly-settings-dimmed");
      }
    }
  }

  // Both lists of a move between lanes report a change; one write after both covers them.
  void WidgetEditor::schedule_commit() {
    if (!commit_idle_.connected()) {
      commit_idle_ = Glib::signal_idle().connect([this] {
        commit();
        return false;
      });
    }
  }

  void WidgetEditor::commit() {
    commit_idle_.disconnect();
    const config::Snapshot& snapshot = context_.store.snapshot();
    std::vector<config::Change> changes;
    for (const LaneView& lane : lanes_) {
      const std::vector<std::string> ids = lane.list->ids();
      if (ids != snapshot.get_list(config::lane_key(lane.lane))) {
        changes.push_back(config::Change{std::string{config::lane_key(lane.lane)}, config::Value{ids}});
      }
    }
    if (!changes.empty() && !context_.store.set_all(std::move(changes))) {
      rebuild(); // Refused: show what is really in effect.
    }
  }

  void WidgetEditor::move_to_neighbor(std::size_t lane, const std::string& id, int direction) {
    const auto target = static_cast<int>(lane) + direction;
    if (target < 0 || target >= static_cast<int>(lanes_.size())) {
      return;
    }
    ui::ReorderableList& from = *lanes_[lane].list;
    ui::ReorderableList& to = *lanes_[static_cast<std::size_t>(target)].list;
    const std::vector<std::string> ids = from.ids();
    const auto position = static_cast<int>(std::ranges::find(ids, id) - ids.begin());
    if (from.transfer_row(id, to, std::min(position, to.row_count()))) {
      to.focus_row(id);
    }
  }

} // namespace shelly::settings
