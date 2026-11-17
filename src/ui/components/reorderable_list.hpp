#pragma once

#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <gtkmm/listbox.h>
#include <sigc++/signal.h>
#include <string>
#include <vector>

namespace shelly::ui {

  // A list whose rows the user can reorder (DS-20, SET-32): the lanes of the widget
  // editor, the session actions.
  //
  //   - Drag a row by its handle. A line shows where it will land, and an empty list
  //     shows a drop target.
  //   - Lists that share a group exchange rows, so a row can be dragged from one lane
  //     to another.
  //   - Keyboard: Alt+Up and Alt+Down move the focused row. Alt+Left and Alt+Right ask
  //     the owner to move it to the neighbouring list.
  //
  // The list moves the rows itself and then emits signal_changed(); the owner reads
  // ids() and stores the new order.
  class ReorderableList : public Gtk::Box {
  public:
    ReorderableList();
    ~ReorderableList() override;

    // Lists with the same non-empty group accept each other's rows.
    void set_group(const std::string& group);

    // What an empty list shows; it is also the drop target.
    void set_placeholder(const Glib::ustring& text);

    // Adds a row at the end. `content` is what the row shows after its drag handle.
    void append_row(const std::string& id, Gtk::Widget& content);
    void remove_all_rows();

    [[nodiscard]] std::vector<std::string> ids() const;
    [[nodiscard]] int row_count() const;

    // Moves a row to `position` in this list. Returns false when nothing moved.
    bool move_row(const std::string& id, int position);
    // Moves a row into `target` at `position`. Returns false when nothing moved.
    bool transfer_row(const std::string& id, ReorderableList& target, int position);
    void focus_row(const std::string& id);
    // The row showing `id`, for scrolling to it and highlighting it; nullptr if none.
    [[nodiscard]] Gtk::Widget* row_widget(const std::string& id) const;

    // Emitted after the rows of this list changed through a drag or the keyboard.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

    // Alt+Left (-1) or Alt+Right (+1) on a row: the owner knows which list is next.
    [[nodiscard]] sigc::signal<void(const std::string&, int)>& signal_move_to_neighbor() {
      return signal_move_to_neighbor_;
    }

  private:
    class Row;
    friend class Row;

    [[nodiscard]] Row* find_row(const std::string& id) const;
    [[nodiscard]] Row* row_at(int index) const;
    [[nodiscard]] bool accepts_current_drag() const;
    [[nodiscard]] int drop_index_at(double y) const;
    void show_drop_indicator(int index);
    void clear_drop_indicator();
    bool drop_current_drag(int index);
    void insert_existing(Row& row, int position);
    void refresh_placeholder();

    Gtk::ListBox list_;
    Gtk::Label placeholder_;
    std::string group_;
    Row* indicated_ = nullptr;
    sigc::signal<void()> signal_changed_;
    sigc::signal<void(const std::string&, int)> signal_move_to_neighbor_;
  };

} // namespace shelly::ui
