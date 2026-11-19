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

    // A tooltip for the whole row, such as why it is disabled (SET-11). Shown wherever
    // the row has no tooltip of its own: over a cut-off description that comes first,
    // and the control's own tooltip wins over its control. Empty removes it.
    void set_note(const Glib::ustring& note);

    // The control on the right. Replaces any previous one. The row's label names it for
    // screen readers (NFR-06).
    void set_control(Gtk::Widget& control);

    // Disables the control and dims the text (SET-11, SET-15). The row itself stays
    // sensitive, so its note still shows when the pointer is over the text: GTK sends
    // the pointer over an insensitive widget to its parent, which would have no tooltip.
    void set_enabled(bool enabled);

    // A widget before the label: a glyph, a drag handle, an avatar.
    void set_leading(Gtk::Widget& leading);
    // A control too wide for the right end (a group of chips), under the description and
    // as wide as the text. Enabled and disabled with the control.
    void set_detail(Gtk::Widget& detail);

  private:
    Gtk::Box text_;
    Gtk::Label label_;
    Gtk::Label description_;
    Glib::ustring note_;
    Gtk::Widget* control_ = nullptr;
    Gtk::Widget* leading_ = nullptr;
    Gtk::Widget* detail_ = nullptr;
  };

} // namespace shelly::ui
