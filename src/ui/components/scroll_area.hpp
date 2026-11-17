#pragma once

#include <gdkmm/frameclock.h>
#include <gtkmm/scrolledwindow.h>

namespace shelly::ui {

  // A vertically scrolling region with Shelly's thin overlay scrollbar (DS-20).
  // Gtk::ScrolledWindow with the styling applied; use set_child() for the content.
  class ScrollArea : public Gtk::ScrolledWindow {
  public:
    ScrollArea();
    ~ScrollArea() override;

    // While something is dragged over the area, scroll it when the pointer comes near
    // the top or bottom edge, faster the closer it gets (SET-32: lists auto-scroll at
    // their edges).
    void enable_drag_autoscroll();

    // Scrolls so that `descendant` is in view: centred when it fits, its top edge at the
    // top otherwise. Returns false, changing nothing, while it has no place yet (not
    // laid out, or not inside this area).
    bool scroll_to(Gtk::Widget& descendant);

  private:
    void set_drag_velocity(double pixels_per_frame);
    bool on_tick(const Glib::RefPtr<Gdk::FrameClock>& clock);

    double velocity_ = 0.0;
    guint tick_id_ = 0;
  };

} // namespace shelly::ui
