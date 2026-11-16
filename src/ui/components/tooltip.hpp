#pragma once

#include <glibmm/ustring.h>
#include <gtkmm/widget.h>

namespace shelly::ui {

  // Tooltips (DS-41): plain text, one line where possible, never controls. The look
  // comes from the shared stylesheet; the delay is GTK's (about 500 ms).
  //
  // Every bar widget and every icon-only control has one. Lock surfaces have none
  // (ARCH-24): do not call this for anything shown on the lock screen.
  void set_tooltip(Gtk::Widget& widget, const Glib::ustring& text);

  void clear_tooltip(Gtk::Widget& widget);

} // namespace shelly::ui
