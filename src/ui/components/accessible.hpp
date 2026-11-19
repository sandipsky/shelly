#pragma once

#include <glibmm/ustring.h>
#include <gtkmm/widget.h>

// Accessible names (NFR-06): every control that has no text of its own is named, so a
// screen reader can say what it is. IconButton names itself; these are for the rest.
namespace shelly::ui {

  // `widget` is called `label` (GTK_ACCESSIBLE_PROPERTY_LABEL).
  void set_accessible_label(Gtk::Widget& widget, const Glib::ustring& label);

  // `widget` is named by the text of `label`, a visible label beside it, and described by
  // `description` when there is one (GTK_ACCESSIBLE_RELATION_LABELLED_BY, DESCRIBED_BY).
  void set_labelled_by(Gtk::Widget& widget, Gtk::Widget& label, Gtk::Widget* description = nullptr);

} // namespace shelly::ui
