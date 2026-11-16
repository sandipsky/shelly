#pragma once

#include <gtkmm/box.h>
#include <gtkmm/label.h>

namespace shelly::ui {

  // One setting or one piece of information (DS-20, SET-04): a label, an optional
  // description under it, and one control aligned to the right.
  //
  // The label never wraps; the description wraps to at most two lines (D37). Both
  // end in an ellipsis when space runs out (DS-53), and a cut-off description is
  // available in full as a tooltip.
  class Row : public Gtk::Box {
  public:
    explicit Row(const Glib::ustring& label, const Glib::ustring& description = {});

    void set_label(const Glib::ustring& label);
    void set_description(const Glib::ustring& description);

    // The control on the right. Replaces any previous one.
    void set_control(Gtk::Widget& control);

    // A widget before the label: a glyph, a drag handle, an avatar.
    void set_leading(Gtk::Widget& leading);

  private:
    Gtk::Box text_;
    Gtk::Label label_;
    Gtk::Label description_;
    Gtk::Widget* control_ = nullptr;
    Gtk::Widget* leading_ = nullptr;
  };

} // namespace shelly::ui
