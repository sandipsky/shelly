#include "ui/bar/bar_window.hpp"

#include "core/log.hpp"
#include "core/tokens.hpp"
#include "ui/bar/widget_factory.hpp"
#include "ui/bar/widget_host.hpp"
#include "ui/components/stylesheet.hpp"

#include <algorithm>
#include <cairo.h>
#include <gdkmm/frameclock.h>
#include <gdkmm/surface.h>
#include <glibmm/main.h>
#include <gtk4-layer-shell.h>
#include <gtkmm/eventcontrollermotion.h>

namespace shelly::ui::bar {

  namespace {

    constexpr log::Domain kLog{"bar"};

    // ARCH-25: a stable namespace, so users can write compositor layer rules for the bar.
    constexpr const char* kNamespace = "shelly-bar";

    // The bar's content while auto-hide has it off screen (the CSS slides it, DS-05).
    constexpr const char* kConcealedClass = "concealed";

    const char* edge_class(Edge edge) {
      switch (edge) {
      case Edge::Top:
        return "top";
      case Edge::Bottom:
        return "bottom";
      case Edge::Left:
        return "left";
      case Edge::Right:
        return "right";
      }
      return "top";
    }

    autohide::Side side_of(Edge edge) {
      switch (edge) {
      case Edge::Top:
        return autohide::Side::Top;
      case Edge::Bottom:
        return autohide::Side::Bottom;
      case Edge::Left:
        return autohide::Side::Left;
      case Edge::Right:
        return autohide::Side::Right;
      }
      return autohide::Side::Top;
    }

    autohide::Ms now_ms() { return g_get_monotonic_time() / 1000; }

  } // namespace

  BarWindow::BarWindow(const Glib::RefPtr<Gdk::Monitor>& monitor, Edge edge, const Services& services)
      : monitor_(monitor), edge_(edge), services_(services) {
    const bool vertical = is_vertical(edge_);
    const Gtk::Orientation along = vertical ? Gtk::Orientation::VERTICAL : Gtk::Orientation::HORIZONTAL;

    add_css_class(kRootClass);
    add_css_class("shelly-bar");
    add_css_class(edge_class(edge_));
    add_css_class(vertical ? "vertical" : "horizontal");
    set_decorated(false);
    set_title("Shelly bar");

    // The layer surface. All of this has to happen before the window is realized.
    GtkWindow* window = gobj();
    gtk_layer_init_for_window(window);
    gtk_layer_set_namespace(window, kNamespace);
    gtk_layer_set_layer(window, GTK_LAYER_SHELL_LAYER_TOP); // BAR-10
    gtk_layer_set_monitor(window, monitor_->gobj());
    gtk_layer_set_keyboard_mode(window, GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);

    // BAR-10: full length of its edge, flush to it. Anchoring to the edge and to both
    // ends of it makes the compositor stretch the bar along the edge.
    gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_TOP, edge_ != Edge::Bottom);
    gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_BOTTOM, edge_ != Edge::Top);
    gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_LEFT, edge_ != Edge::Right);
    gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_RIGHT, edge_ != Edge::Left);

    // BAR-11: the centre lane on the bar's midpoint; the outer lanes shrink first.
    for (Gtk::Box* lane : {&start_, &center_, &end_}) {
      lane->set_orientation(along);
      lane->add_css_class("shelly-bar-lane");
    }
    start_.add_css_class("start");
    center_.add_css_class("center");
    end_.add_css_class("end");
    lanes_ = std::make_unique<BarLanes>(along, start_, center_, end_);
    // The background is on the lanes, not on the window, so that auto-hide can slide the
    // whole visible bar off screen while the surface stays (BAR-14).
    lanes_->add_css_class("shelly-bar-content");
    set_child(*lanes_);

    for (const char* key : {"bar.start", "bar.center", "bar.end"}) {
      connections_.push_back(services_.config.connect(key, [this] { rebuild_lanes(); }));
    }
    connections_.push_back(services_.config.connect("bar.thickness", [this] { apply_thickness(); }));

    // Auto-hide: the pointer, the mode, and what the compositor says about this output.
    const auto motion = Gtk::EventControllerMotion::create();
    motion->signal_enter().connect([this](double, double) {
      autohide_.set_pointer_inside(true);
      apply_autohide();
    });
    motion->signal_leave().connect([this] {
      autohide_.set_pointer_inside(false);
      apply_autohide();
    });
    add_controller(motion);
    connections_.push_back(services_.config.connect("bar.autohide", [this] { follow_mode(); }));
    compositor::Backend& backend = services_.compositor;
    for (sigc::signal<void()>* signal :
         {&backend.signal_workspaces_changed(), &backend.signal_windows_changed(), &backend.signal_overview_changed(),
          &backend.signal_availability_changed()}) {
      connections_.push_back(signal->connect([this] { schedule_compositor_check(); }));
    }
    signal_realize().connect([this] {
      if (const Glib::RefPtr<Gdk::Surface> surface = get_surface()) {
        // The output changed size: the strip follows.
        layout_ = surface->signal_layout().connect([this](int, int) {
          if (strip_only_) {
            apply_input_region(false);
          }
        });
      }
      apply_input_region(shown_);
    });

    // NFR-03: the first frame painted, which is after the compositor configured the
    // surface: the bar is on screen. GTK maps the window at present(), well before.
    signal_map().connect([this] {
      const Glib::RefPtr<Gdk::FrameClock> clock = get_frame_clock();
      if (painted_ || !clock || first_paint_.connected()) {
        return;
      }
      first_paint_ = clock->signal_paint().connect([this] {
        first_paint_.disconnect();
        painted_ = true;
        signal_first_paint_.emit();
      });
    });

    apply_thickness();
    rebuild_lanes();
    follow_mode();
    kLog.debug("bar on {} at the {} edge", monitor_->get_connector().raw(), edge_class(edge_));
  }

  BarWindow::~BarWindow() {
    deadline_timer_.disconnect();
    compositor_check_.disconnect();
    layout_.disconnect();
    first_paint_.disconnect();
    // Before the lanes and their boxes go. A bar is a managed window: when GTK destroys
    // it on close(), gtkmm has already let go of the GtkWindow by the time this runs.
    if (gobj() != nullptr) {
      unset_child();
    }
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  // BAR-01: the thickness is the bar's height at the top and bottom, its width at the
  // sides. The other dimension comes from the output, through the anchors.
  void BarWindow::apply_thickness() {
    const int thickness = static_cast<int>(services_.config.snapshot().get_int("bar.thickness"));
    if (is_vertical(edge_)) {
      set_size_request(thickness, -1);
      set_default_size(thickness, -1);
    } else {
      set_size_request(-1, thickness);
      set_default_size(-1, thickness);
    }
  }

  // WGT-01: every widget sits in exactly one lane, in the order the lane lists them. The
  // config layer guarantees that; this only has to build what the lists say.
  void BarWindow::rebuild_lanes() {
    const config::Snapshot& settings = services_.config.snapshot();
    fill_lane(start_, settings.get_list("bar.start"));
    fill_lane(center_, settings.get_list("bar.center"));
    fill_lane(end_, settings.get_list("bar.end"));
  }

  void BarWindow::fill_lane(Gtk::Box& lane, const config::StringList& ids) {
    while (Gtk::Widget* child = lane.get_first_child()) {
      lane.remove(*child);
    }
    const Context context{services_, monitor_->get_connector().raw(), edge_};
    for (const std::string& id : ids) {
      std::unique_ptr<BarWidget> widget = create_widget(id, context);
      if (!widget) {
        continue; // Not built yet; it arrives with its milestone.
      }
      lane.append(*Gtk::make_managed<WidgetHost>(std::move(widget), services_.config, services_.panels));
    }
  }

  void BarWindow::set_panel_open(bool open) {
    autohide_.set_panel_open(open);
    apply_autohide();
  }

  // BAR-07: Off reserves the bar's thickness (BAR-13); On and Smart reserve nothing,
  // shown or hidden (BAR-14, D234). The mode changes in place (BAR-17).
  void BarWindow::follow_mode() {
    const autohide::Mode mode = autohide::mode_from_config(services_.config.snapshot().get_string("bar.autohide"));
    autohide_.set_mode(mode);
    if (mode == autohide::Mode::Off) {
      remove_css_class("autohide");
    } else {
      add_css_class("autohide");
    }
    if (autohide_.reserves()) {
      gtk_layer_auto_exclusive_zone_enable(gobj());
    } else {
      gtk_layer_set_exclusive_zone(gobj(), 0);
    }
    follow_compositor();
    apply_autohide();
  }

  // BAR-15: the active workspace of this bar's output, for the brief reveal on a switch,
  // and whether Smart pins the bar: the overview is open, or that workspace has no
  // windows (the reference's smartAutoHideWantsPinnedVisible).
  void BarWindow::follow_compositor() {
    const compositor::Backend& backend = services_.compositor;
    const std::string output = monitor_->get_connector().raw();
    std::string active;
    for (const compositor::Workspace& workspace : backend.workspaces()) {
      if (workspace.active && workspace.output == output) {
        active = workspace.id;
        break;
      }
    }
    autohide_.set_active_workspace(active, now_ms());
    autohide_.set_pinned(backend.overview_open() || !backend.active_workspace_has_windows(output));
  }

  // Workspaces, windows and the overview often change together (a window moving to
  // another workspace): one look once they have settled, as in the reference.
  void BarWindow::schedule_compositor_check() {
    if (compositor_check_.connected()) {
      return;
    }
    compositor_check_ = Glib::signal_idle().connect([this] {
      compositor_check_ = sigc::connection{}; // This source ends by returning false.
      follow_compositor();
      apply_autohide();
      return false;
    });
  }

  void BarWindow::apply_autohide() {
    deadline_timer_.disconnect();
    if (const std::optional<autohide::Ms> deadline = autohide_.deadline()) {
      const auto delay = static_cast<unsigned int>(std::max<autohide::Ms>(0, *deadline - now_ms()));
      deadline_timer_ = Glib::signal_timeout().connect(
          [this] {
            deadline_timer_ = sigc::connection{}; // This source ends by returning false.
            autohide_.tick(now_ms());
            apply_autohide();
            return false;
          },
          delay
      );
    }

    const bool shown = autohide_.shown();
    if (shown != shown_) {
      shown_ = shown;
      kLog.debug("bar on {} {}", monitor_->get_connector().raw(), shown_ ? "revealed" : "hidden");
      // The slide itself is CSS: --shelly-motion-bar, instant without animations (§4.2).
      if (shown_) {
        lanes_->remove_css_class(kConcealedClass);
      } else {
        lanes_->add_css_class(kConcealedClass);
      }
    }
    apply_input_region(shown_);
  }

  // A shown bar takes the pointer everywhere; a hidden one only on its strip at the
  // screen edge. The strip is set as the slide starts, so a click can never land on a
  // widget that is on its way out.
  void BarWindow::apply_input_region(bool whole) {
    const Glib::RefPtr<Gdk::Surface> surface = get_surface();
    if (!surface) {
      return; // Applied on realize.
    }
    if (whole) {
      if (strip_only_) {
        strip_only_ = false;
        gdk_surface_set_input_region(surface->gobj(), nullptr);
        queue_draw(); // GDK sends the region with the next frame.
      }
      return;
    }
    const autohide::Rect strip = autohide::trigger_strip(side_of(edge_), surface->get_width(), surface->get_height());
    if (strip_only_ && strip == strip_) {
      return;
    }
    strip_ = strip;
    const cairo_rectangle_int_t rectangle{strip.x, strip.y, strip.width, strip.height};
    cairo_region_t* region = cairo_region_create_rectangle(&rectangle);
    gdk_surface_set_input_region(surface->gobj(), region);
    cairo_region_destroy(region);
    strip_only_ = true;
    queue_draw();
  }

} // namespace shelly::ui::bar
