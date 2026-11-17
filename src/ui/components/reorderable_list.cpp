#include "ui/components/reorderable_list.hpp"

#include "core/tokens.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/tooltip.hpp"

#include <algorithm>
#include <gdkmm/contentprovider.h>
#include <glibmm/value.h>
#include <gtk/gtk.h>
#include <gtkmm/dragsource.h>
#include <gtkmm/droptarget.h>
#include <gtkmm/eventcontrollerkey.h>
#include <gtkmm/listboxrow.h>
#include <gtkmm/widgetpaintable.h>

namespace shelly::ui {

  namespace {

    // The drag payload. Rows only ever move inside this process, so the payload just has
    // to be recognisable; the row being dragged is tracked in Row::dragging.
    constexpr const char* kPayload = "shelly-reorderable-row";

    bool has_alt(Gdk::ModifierType state) {
      return (static_cast<unsigned>(state) & static_cast<unsigned>(Gdk::ModifierType::ALT_MASK)) != 0;
    }

  } // namespace

  // ---- Row -------------------------------------------------------------------------------------

  class ReorderableList::Row : public Gtk::ListBoxRow {
  public:
    Row(ReorderableList& owner_list, std::string row_id, Gtk::Widget& content);

    std::string id;
    ReorderableList* owner; // Changes when the row is dragged into another list.

    // The row being dragged right now, in any list; nullptr otherwise.
    static inline Row* dragging = nullptr;

  private:
    bool on_key(guint keyval, Gdk::ModifierType state);

    Gtk::Box box_;
    Gtk::Box handle_;
  };

  ReorderableList::Row::Row(ReorderableList& owner_list, std::string row_id, Gtk::Widget& content)
      : id(std::move(row_id)), owner(&owner_list), box_(Gtk::Orientation::HORIZONTAL, tokens::space_2),
        handle_(Gtk::Orientation::HORIZONTAL, 0) {
    add_css_class("shelly-reorderable-row");
    set_activatable(false);

    handle_.add_css_class("shelly-reorderable-handle");
    handle_.append(*Gtk::make_managed<Icon>(glyphs::glyph("grip-vertical"), IconSize::Panel));
    handle_.set_valign(Gtk::Align::CENTER);
    set_tooltip(handle_, "Drag to reorder"); // SET-35
    box_.append(handle_);

    content.set_hexpand(true);
    box_.append(content);
    set_child(box_);

    // Dragging starts from the handle only, so controls inside the row stay clickable.
    const auto source = Gtk::DragSource::create();
    source->set_actions(Gdk::DragAction::MOVE);
    source->signal_prepare().connect(
        [this](double, double) -> Glib::RefPtr<Gdk::ContentProvider> {
          dragging = this;
          Glib::Value<Glib::ustring> payload;
          payload.init(payload.value_type());
          payload.set(kPayload);
          return Gdk::ContentProvider::create(payload);
        },
        false
    );
    source->signal_drag_begin().connect([this, source](const Glib::RefPtr<Gdk::Drag>&) {
      // The row itself follows the pointer, which reads as the row being lifted.
      source->set_icon(Gtk::WidgetPaintable::create(*this), 0, 0);
      add_css_class("dragging");
    });
    source->signal_drag_end().connect([this](const Glib::RefPtr<Gdk::Drag>&, bool) {
      remove_css_class("dragging");
      if (dragging == this) {
        dragging = nullptr;
      }
      owner->clear_drop_indicator();
    });
    handle_.add_controller(source);

    const auto keys = Gtk::EventControllerKey::create();
    keys->signal_key_pressed().connect(
        [this](guint keyval, guint, Gdk::ModifierType state) { return on_key(keyval, state); }, false
    );
    add_controller(keys);
  }

  bool ReorderableList::Row::on_key(guint keyval, Gdk::ModifierType state) {
    if (!has_alt(state)) {
      return false;
    }
    const int index = get_index();
    switch (keyval) {
    case GDK_KEY_Up:
    case GDK_KEY_KP_Up:
      if (index > 0) {
        owner->move_row(id, index - 1);
        owner->focus_row(id);
      }
      return true;
    case GDK_KEY_Down:
    case GDK_KEY_KP_Down:
      if (index + 1 < owner->row_count()) {
        owner->move_row(id, index + 1);
        owner->focus_row(id);
      }
      return true;
    case GDK_KEY_Left:
    case GDK_KEY_KP_Left:
      owner->signal_move_to_neighbor_.emit(id, -1);
      return true;
    case GDK_KEY_Right:
    case GDK_KEY_KP_Right:
      owner->signal_move_to_neighbor_.emit(id, 1);
      return true;
    default:
      return false;
    }
  }

  // ---- List ------------------------------------------------------------------------------------

  ReorderableList::ReorderableList() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
    add_css_class("shelly-reorderable");

    list_.add_css_class("shelly-reorderable-list");
    list_.set_selection_mode(Gtk::SelectionMode::NONE);

    append(list_);

    // The list's own placeholder does not come back once its last row is moved away, so
    // the empty state is a sibling that follows the row count (refresh_placeholder()).
    placeholder_.add_css_class("shelly-reorderable-placeholder");
    placeholder_.set_text("Drop here");
    append(placeholder_);

    const auto target = Gtk::DropTarget::create(G_TYPE_STRING, Gdk::DragAction::MOVE);
    target->signal_motion().connect(
        [this](double, double y) {
          if (!accepts_current_drag()) {
            return Gdk::DragAction{};
          }
          show_drop_indicator(drop_index_at(y));
          return Gdk::DragAction::MOVE;
        },
        false
    );
    target->signal_leave().connect([this] { clear_drop_indicator(); });
    target->signal_drop().connect(
        [this](const Glib::ValueBase&, double, double y) {
          if (!accepts_current_drag()) {
            return false;
          }
          return drop_current_drag(drop_index_at(y));
        },
        false
    );
    // On the whole component, so an empty list still takes drops on its placeholder.
    add_controller(target);
    refresh_placeholder();
  }

  ReorderableList::~ReorderableList() {
    // A row of this list may still be mid-drag when the list goes away.
    if (Row::dragging != nullptr && Row::dragging->owner == this) {
      Row::dragging = nullptr;
    }
  }

  void ReorderableList::set_group(const std::string& group) { group_ = group; }

  void ReorderableList::set_placeholder(const Glib::ustring& text) { placeholder_.set_text(text); }

  void ReorderableList::append_row(const std::string& id, Gtk::Widget& content) {
    list_.append(*Gtk::make_managed<Row>(*this, id, content));
    refresh_placeholder();
  }

  void ReorderableList::remove_all_rows() {
    clear_drop_indicator();
    list_.remove_all();
    refresh_placeholder();
  }

  void ReorderableList::refresh_placeholder() {
    const bool empty = row_at(0) == nullptr;
    list_.set_visible(!empty);
    placeholder_.set_visible(empty);
  }

  ReorderableList::Row* ReorderableList::row_at(int index) const {
    // Every row in list_ is a Row: they are only ever added by append_row() and insert_existing().
    return static_cast<Row*>(const_cast<Gtk::ListBox&>(list_).get_row_at_index(index));
  }

  int ReorderableList::row_count() const {
    int count = 0;
    while (row_at(count) != nullptr) {
      ++count;
    }
    return count;
  }

  std::vector<std::string> ReorderableList::ids() const {
    std::vector<std::string> out;
    for (int index = 0; Row* row = row_at(index); ++index) {
      out.push_back(row->id);
    }
    return out;
  }

  ReorderableList::Row* ReorderableList::find_row(const std::string& id) const {
    for (int index = 0; Row* row = row_at(index); ++index) {
      if (row->id == id) {
        return row;
      }
    }
    return nullptr;
  }

  Gtk::Widget* ReorderableList::row_widget(const std::string& id) const { return find_row(id); }

  void ReorderableList::focus_row(const std::string& id) {
    if (Row* row = find_row(id)) {
      row->grab_focus();
    }
  }

  void ReorderableList::insert_existing(Row& row, int position) {
    row.owner = this;
    list_.insert(row, std::clamp(position, 0, row_count()));
    refresh_placeholder();
  }

  bool ReorderableList::move_row(const std::string& id, int position) {
    Row* row = find_row(id);
    if (row == nullptr) {
      return false;
    }
    position = std::clamp(position, 0, row_count() - 1);
    if (row->get_index() == position) {
      return false;
    }
    // The list owns the row; hold a reference across the remove so it survives.
    g_object_ref(row->gobj());
    list_.remove(*row);
    insert_existing(*row, position);
    g_object_unref(row->gobj());
    signal_changed_.emit();
    return true;
  }

  bool ReorderableList::transfer_row(const std::string& id, ReorderableList& target, int position) {
    if (&target == this) {
      return move_row(id, position);
    }
    Row* row = find_row(id);
    if (row == nullptr) {
      return false;
    }
    g_object_ref(row->gobj());
    list_.remove(*row);
    refresh_placeholder();
    target.insert_existing(*row, position);
    g_object_unref(row->gobj());
    signal_changed_.emit();
    target.signal_changed_.emit();
    return true;
  }

  // ---- Drag and drop ---------------------------------------------------------------------------

  bool ReorderableList::accepts_current_drag() const {
    const Row* row = Row::dragging;
    if (row == nullptr) {
      return false; // A text drop from somewhere else.
    }
    return row->owner == this || (!group_.empty() && row->owner->group_ == group_);
  }

  // Where a drop at height `y` would insert: before the first row whose middle is below y.
  int ReorderableList::drop_index_at(double y) const {
    int index = 0;
    for (; Row* row = row_at(index); ++index) {
      graphene_rect_t bounds;
      if (gtk_widget_compute_bounds(
              GTK_WIDGET(row->gobj()), GTK_WIDGET(const_cast<ReorderableList*>(this)->gobj()), &bounds
          )
          == 0) {
        continue;
      }
      if (y < static_cast<double>(bounds.origin.y) + static_cast<double>(bounds.size.height) / 2.0) {
        return index;
      }
    }
    return index;
  }

  void ReorderableList::show_drop_indicator(int index) {
    clear_drop_indicator();
    const int count = row_count();
    if (count == 0) {
      placeholder_.add_css_class("drop-target");
      return;
    }
    if (index < count) {
      indicated_ = row_at(index);
      indicated_->add_css_class("drop-before");
    } else {
      indicated_ = row_at(count - 1);
      indicated_->add_css_class("drop-after");
    }
  }

  void ReorderableList::clear_drop_indicator() {
    placeholder_.remove_css_class("drop-target");
    if (indicated_ != nullptr) {
      indicated_->remove_css_class("drop-before");
      indicated_->remove_css_class("drop-after");
      indicated_ = nullptr;
    }
  }

  bool ReorderableList::drop_current_drag(int index) {
    Row* row = Row::dragging;
    clear_drop_indicator();
    if (row == nullptr) {
      return false;
    }
    ReorderableList* source = row->owner;
    const std::string id = row->id;

    if (source == this) {
      // `index` counts the dragged row itself; removing it shifts everything after it up.
      const int from = row->get_index();
      const int position = from < index ? index - 1 : index;
      move_row(id, position);
      return true;
    }
    return source->transfer_row(id, *this, index);
  }

} // namespace shelly::ui
