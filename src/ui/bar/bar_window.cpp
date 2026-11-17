#include "ui/bar/bar_window.hpp"

#include "core/log.hpp"
#include "core/tokens.hpp"
#include "ui/bar/widget_factory.hpp"
#include "ui/bar/widget_host.hpp"
#include "ui/components/stylesheet.hpp"

#include <gtk4-layer-shell.h>

namespace shelly::ui::bar {

  namespace {

    constexpr log::Domain kLog{"bar"};

    // ARCH-25: a stable namespace, so users can write compositor layer rules for the bar.
    constexpr const char* kNamespace = "shelly-bar";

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

    // BAR-13 (auto-hide Off): reserve the bar's thickness. On and Smart are M9.
    gtk_layer_auto_exclusive_zone_enable(window);

    // BAR-11: the centre lane on the bar's midpoint; the outer lanes shrink first.
    for (Gtk::Box* lane : {&start_, &center_, &end_}) {
      lane->set_orientation(along);
      lane->add_css_class("shelly-bar-lane");
    }
    start_.add_css_class("start");
    center_.add_css_class("center");
    end_.add_css_class("end");
    lanes_ = std::make_unique<BarLanes>(along, start_, center_, end_);
    set_child(*lanes_);

    for (const char* key : {"bar.start", "bar.center", "bar.end"}) {
      connections_.push_back(services_.config.connect(key, [this] { rebuild_lanes(); }));
    }
    connections_.push_back(services_.config.connect("bar.thickness", [this] { apply_thickness(); }));

    apply_thickness();
    rebuild_lanes();
    kLog.debug("bar on {} at the {} edge", monitor_->get_connector().raw(), edge_class(edge_));
  }

  BarWindow::~BarWindow() {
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

} // namespace shelly::ui::bar
