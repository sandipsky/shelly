#pragma once

#include <glibmm/ustring.h>
#include <gtkmm/enums.h>
#include <gtkmm/widget.h>

namespace shelly::ui {

  // Tooltips (DS-41): plain text, one line where possible, never controls. The look
  // comes from the shared stylesheet; the delay is GTK's (about 500 ms).
  //
  // Every bar widget and every icon-only control has one. Lock surfaces have none
  // (ARCH-24): do not call this for anything shown on the lock screen.
  void set_tooltip(Gtk::Widget& widget, const Glib::ustring& text);

  void clear_tooltip(Gtk::Widget& widget);

  // DS-41 on the bar: "bar tooltips open on the side of the bar that faces into the
  // screen". GTK's own tooltips always open below the pointer, which on a left or right
  // bar covers the bar and runs off the screen's edge, so bar widgets use this instead:
  // the same look and delay, on `side` of the widget, 4 px from it, centred on it
  // (docs/parity/bar.md, "Tooltips"). It takes no input, hides on a click, follows text
  // changes while shown, and moving on from one shown tooltip to another widget's shows
  // the next at once. Empty text: no tooltip.
  void set_side_tooltip(Gtk::Widget& widget, const Glib::ustring& text, Gtk::PositionType side);

} // namespace shelly::ui
