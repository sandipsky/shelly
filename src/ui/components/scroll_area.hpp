#pragma once

#include <gtkmm/scrolledwindow.h>

namespace shelly::ui {

  // A vertically scrolling region with Shelly's thin overlay scrollbar (DS-20).
  // Gtk::ScrolledWindow with the styling applied; use set_child() for the content.
  class ScrollArea : public Gtk::ScrolledWindow {
  public:
    ScrollArea();
  };

} // namespace shelly::ui
