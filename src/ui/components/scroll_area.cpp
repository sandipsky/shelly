#include "ui/components/scroll_area.hpp"

namespace shelly::ui {

  ScrollArea::ScrollArea() {
    add_css_class("shelly-scroll");
    set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    // The scrollbar floats over the content, so content width never changes when it appears.
    set_overlay_scrolling(true);
    set_has_frame(false);
  }

} // namespace shelly::ui
