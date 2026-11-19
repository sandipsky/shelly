#pragma once

#include "core/autohide.hpp"
#include "ui/bar/bar_lanes.hpp"
#include "ui/bar/bar_widget.hpp"

#include <gdkmm/monitor.h>
#include <gtkmm/box.h>
#include <gtkmm/window.h>
#include <memory>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <vector>

namespace shelly::ui::bar {

  // The bar on one output (BAR-10, MON-01): a layer surface on the `top` layer with the
  // namespace "shelly-bar" (ARCH-25), spanning its edge, flush and square-cornered.
  //
  // Three lanes, Start, Center and End (BAR-11). Center is centred on the bar itself,
  // not between the other two; when space runs out the lanes shrink before anything
  // overlaps. On a vertical bar the lanes run top to bottom (BAR-12).
  //
  // Auto-hide (BAR-07, BAR-13 to BAR-15; docs/parity/bar.md). Off reserves the bar's
  // thickness so windows do not go under it. On and Smart reserve nothing; the surface
  // stays mapped at full size and its content, background included, slides off towards
  // the screen edge. A hidden bar takes the pointer only on a 3 px strip along that edge,
  // which reveals it. What decides shown or hidden is autohide::Machine.
  //
  // The edge is fixed for the window's lifetime: the BarManager builds a new window
  // when the position changes (BAR-17). Everything else, the auto-hide mode included,
  // updates in place.
  class BarWindow : public Gtk::Window {
  public:
    BarWindow(const Glib::RefPtr<Gdk::Monitor>& monitor, Edge edge, const Services& services);
    ~BarWindow() override;

    [[nodiscard]] const Glib::RefPtr<Gdk::Monitor>& monitor() const { return monitor_; }
    [[nodiscard]] Edge edge() const { return edge_; }

    // DS-42: a panel opened from one of this bar's widgets is open, so the bar stays
    // revealed.
    void set_panel_open(bool open);

    // NFR-03: emitted once, when the bar's first frame has been painted.
    [[nodiscard]] sigc::signal<void()>& signal_first_paint() { return signal_first_paint_; }
    [[nodiscard]] bool painted() const { return painted_; }

  private:
    void apply_thickness();
    void rebuild_lanes();
    void fill_lane(Gtk::Box& lane, const config::StringList& ids);

    // Auto-hide.
    void follow_mode();
    void follow_compositor();
    void schedule_compositor_check();
    void apply_autohide();
    void apply_input_region(bool whole);

    Glib::RefPtr<Gdk::Monitor> monitor_;
    Edge edge_;
    Services services_;

    Gtk::Box start_;
    Gtk::Box center_;
    Gtk::Box end_;
    // After the boxes: it holds them, and goes first. It also carries the bar's background
    // and is what slides when auto-hide hides the bar.
    std::unique_ptr<BarLanes> lanes_;

    autohide::Machine autohide_;
    bool shown_ = true;
    bool strip_only_ = false; // The input region is the trigger strip...
    autohide::Rect strip_;    // ...this one.
    sigc::connection deadline_timer_;
    sigc::connection compositor_check_;
    sigc::connection layout_;
    sigc::connection first_paint_; // NFR-03
    bool painted_ = false;
    sigc::signal<void()> signal_first_paint_;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::ui::bar
