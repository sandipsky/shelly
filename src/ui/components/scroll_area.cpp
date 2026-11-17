#include "ui/components/scroll_area.hpp"

#include "core/tokens.hpp"

#include <algorithm>
#include <gtk/gtk.h>
#include <gtkmm/adjustment.h>
#include <gtkmm/dropcontrollermotion.h>

namespace shelly::ui {

  namespace {

    // The band along each edge where a drag scrolls, and the fastest it scrolls there.
    constexpr double kEdgeBand = tokens::control_height_large;
    constexpr double kMaxStep = tokens::space_4; // Pixels per frame, right at the edge.

  } // namespace

  ScrollArea::ScrollArea() {
    add_css_class("shelly-scroll");
    set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    // The scrollbar floats over the content, so content width never changes when it appears.
    set_overlay_scrolling(true);
    set_has_frame(false);
  }

  ScrollArea::~ScrollArea() {
    if (tick_id_ != 0) {
      remove_tick_callback(tick_id_);
    }
  }

  void ScrollArea::enable_drag_autoscroll() {
    const auto motion = Gtk::DropControllerMotion::create();
    // Capture phase: the lists inside take the drag events, and this must see them first.
    motion->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    motion->signal_motion().connect([this](double, double y) {
      const double height = get_height();
      if (y < kEdgeBand) {
        set_drag_velocity(-kMaxStep * (1.0 - std::max(y, 0.0) / kEdgeBand));
      } else if (y > height - kEdgeBand) {
        set_drag_velocity(kMaxStep * (1.0 - std::max(height - y, 0.0) / kEdgeBand));
      } else {
        set_drag_velocity(0.0);
      }
    });
    motion->signal_leave().connect([this] { set_drag_velocity(0.0); });
    add_controller(motion);
  }

  void ScrollArea::set_drag_velocity(double pixels_per_frame) {
    velocity_ = pixels_per_frame;
    if (velocity_ != 0.0 && tick_id_ == 0) {
      tick_id_ = add_tick_callback(sigc::mem_fun(*this, &ScrollArea::on_tick));
    }
  }

  bool ScrollArea::on_tick(const Glib::RefPtr<Gdk::FrameClock>&) {
    if (velocity_ == 0.0) {
      tick_id_ = 0;
      return false; // Removes the callback.
    }
    const Glib::RefPtr<Gtk::Adjustment> adjustment = get_vadjustment();
    const double lowest = adjustment->get_lower();
    const double highest = adjustment->get_upper() - adjustment->get_page_size();
    adjustment->set_value(std::clamp(adjustment->get_value() + velocity_, lowest, std::max(lowest, highest)));
    return true;
  }

  bool ScrollArea::scroll_to(Gtk::Widget& descendant) {
    Gtk::Widget* content = get_child();
    if (content == nullptr || descendant.get_height() <= 0) {
      return false;
    }
    graphene_rect_t bounds;
    if (gtk_widget_compute_bounds(descendant.gobj(), content->gobj(), &bounds) == 0) {
      return false;
    }
    const Glib::RefPtr<Gtk::Adjustment> adjustment = get_vadjustment();
    const double page = adjustment->get_page_size();
    if (page <= 0.0) {
      return false;
    }
    const double top = bounds.origin.y;
    const double height = bounds.size.height;
    const double target = height < page ? top - (page - height) / 2.0 : top;
    const double highest = adjustment->get_upper() - page;
    adjustment->set_value(std::clamp(target, adjustment->get_lower(), std::max(adjustment->get_lower(), highest)));
    return true;
  }

} // namespace shelly::ui
