#pragma once

#include "ui/bar/bar_lanes.hpp"
#include "ui/bar/bar_widget.hpp"

#include <gdkmm/monitor.h>
#include <gtkmm/box.h>
#include <gtkmm/window.h>
#include <memory>
#include <sigc++/connection.h>
#include <vector>

namespace shelly::ui::bar {

  // The bar on one output (BAR-10, MON-01): a layer surface on the `top` layer with the
  // namespace "shelly-bar" (ARCH-25), spanning its edge, flush and square-cornered,
  // reserving its thickness so windows do not go under it (BAR-13).
  //
  // Three lanes, Start, Center and End (BAR-11). Center is centred on the bar itself,
  // not between the other two; when space runs out the lanes shrink before anything
  // overlaps. On a vertical bar the lanes run top to bottom (BAR-12).
  //
  // The edge is fixed for the window's lifetime: the BarManager builds a new window
  // when the position changes (BAR-17). Everything else updates in place.
  class BarWindow : public Gtk::Window {
  public:
    BarWindow(const Glib::RefPtr<Gdk::Monitor>& monitor, Edge edge, const Services& services);
    ~BarWindow() override;

    [[nodiscard]] const Glib::RefPtr<Gdk::Monitor>& monitor() const { return monitor_; }
    [[nodiscard]] Edge edge() const { return edge_; }

  private:
    void apply_thickness();
    void rebuild_lanes();
    void fill_lane(Gtk::Box& lane, const config::StringList& ids);

    Glib::RefPtr<Gdk::Monitor> monitor_;
    Edge edge_;
    Services services_;

    Gtk::Box start_;
    Gtk::Box center_;
    Gtk::Box end_;
    std::unique_ptr<BarLanes> lanes_; // After the boxes: it holds them, and goes first.
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::ui::bar
