#include "ui/components/tooltip.hpp"

namespace shelly::ui {

  void set_tooltip(Gtk::Widget& widget, const Glib::ustring& text) {
    // Text, not markup: titles and device names may contain '<' and '&'.
    widget.set_tooltip_text(text);
  }

  void clear_tooltip(Gtk::Widget& widget) { widget.set_has_tooltip(false); }

} // namespace shelly::ui
