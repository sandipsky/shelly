#include "ui/bar/widget_host.hpp"

#include "ui/components/accessible.hpp"
#include "ui/components/tooltip.hpp"

#include <cmath>
#include <format>
#include <gtkmm/eventcontrollermotion.h>
#include <gtkmm/eventcontrollerscroll.h>
#include <gtkmm/gestureclick.h>

namespace shelly::ui::bar {

  WidgetHost::WidgetHost(std::unique_ptr<BarWidget> widget, config::Store& config, ui::PanelManager& panels)
      : Gtk::Box(Gtk::Orientation::HORIZONTAL, 0), widget_(std::move(widget)), config_(config), panels_(panels),
        visible_key_(std::format("widget.{}.visible", widget_->id())) {
    add_css_class("shelly-bar-widget");
    add_css_class(std::format("shelly-bar-widget-{}", widget_->id()));
    if (widget_->hover_tints_whole_widget()) {
      add_css_class("hoverable");
    }
    // The host is the hit target: it spans the bar's whole thickness, so the pointer can
    // rest on the screen edge and still be on the widget. The widget's own box inside
    // it is the pill that shows the hover tint (docs/parity/bar.md, "Hover highlight").
    const bool vertical = widget_->on_vertical_bar();
    set_halign(vertical ? Gtk::Align::FILL : Gtk::Align::CENTER);
    set_valign(vertical ? Gtk::Align::CENTER : Gtk::Align::FILL);
    widget_->set_hexpand(vertical);
    widget_->set_vexpand(!vertical);
    widget_->set_halign(vertical ? Gtk::Align::FILL : Gtk::Align::CENTER);
    widget_->set_valign(vertical ? Gtk::Align::CENTER : Gtk::Align::FILL);
    append(*widget_);
    if (widget_->reserves_minimum_length()) {
      // D260: the widget hugs its content; the rest of the reserved length is this
      // filler, which contains_vfunc() takes out of the hit target.
      slack_ = std::make_unique<Gtk::Box>();
      slack_->set_can_target(false);
      slack_->set_hexpand(!vertical);
      slack_->set_vexpand(vertical);
      append(*slack_);
      // Set explicitly, so the filler's expand flag stops here and the lane does not
      // hand this widget room it never asked for.
      set_hexpand(false);
      set_vexpand(false);
    }

    // Left and right click (DS-44). The widget decides whether a gesture means anything.
    const auto click = Gtk::GestureClick::create();
    click->set_button(0);
    click->signal_released().connect([this, click](int, double x, double y) {
      if (!contains(x, y)) {
        return; // Pressed here, released elsewhere: not a click.
      }
      const guint button = click->get_current_button();
      if (button == GDK_BUTTON_PRIMARY) {
        widget_->primary_click();
      } else if (button == GDK_BUTTON_SECONDARY) {
        widget_->secondary_click();
      }
    });
    add_controller(click);

    const auto scroll = Gtk::EventControllerScroll::create();
    scroll->set_flags(Gtk::EventControllerScroll::Flags::BOTH_AXES);
    scroll->signal_scroll().connect(
        [this, scroll](double dx, double dy) {
          // A sideways swipe counts like a vertical one; the larger axis wins.
          const double delta = std::abs(dy) >= std::abs(dx) ? dy : dx;
          // DS-43: a wheel reports notches, a touchpad distances in surface units.
          const std::int64_t now_ms = g_get_monotonic_time() / 1000;
          const bool touchpad = scroll->get_unit() == Gdk::ScrollUnit::SURFACE;
          const int step = touchpad ? scroll_.touchpad(delta, now_ms) : scroll_.wheel(delta, now_ms);
          if (step != 0) {
            widget_->scroll(step);
          }
          return true;
        },
        false
    );
    add_controller(scroll);

    // A swipe that ends outside the widget must not leave half a step behind.
    const auto motion = Gtk::EventControllerMotion::create();
    motion->signal_enter().connect([this](double, double) { scroll_.reset(); });
    motion->signal_leave().connect([this] { scroll_.reset(); });
    add_controller(motion);

    connections_.push_back(widget_->signal_changed().connect([this] { refresh(); }));
    connections_.push_back(config_.connect(visible_key_, [this] { refresh(); }));
    connections_.push_back(panels_.signal_changed().connect([this] { refresh(); }));
    refresh();
  }

  WidgetHost::~WidgetHost() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  // The reserved room after a short content is not part of the widget: the pointer
  // there neither tints it nor opens its tooltip, and a click there is no click (D260).
  bool WidgetHost::contains_vfunc(double x, double y) const {
    if (!Gtk::Box::contains_vfunc(x, y)) {
      return false;
    }
    if (!slack_) {
      return true;
    }
    graphene_rect_t bounds;
    if (!gtk_widget_compute_bounds(GTK_WIDGET(slack_->gobj()), GTK_WIDGET(gobj()), &bounds)) {
      return true;
    }
    const bool in_slack = bounds.size.width > 0 && bounds.size.height > 0 && x >= bounds.origin.x &&
                          x < bounds.origin.x + bounds.size.width && y >= bounds.origin.y &&
                          y < bounds.origin.y + bounds.size.height;
    return !in_slack;
  }

  void WidgetHost::refresh() {
    // WGT-01: shown or hidden by its flag. WGT-03: no space while there is nothing to show.
    set_visible(config_.snapshot().get_bool(visible_key_) && widget_->available());

    // DS-41: on the side of the bar that faces into the screen. Bar tooltips stay away
    // while a popup is open (D74): they would cover it.
    set_side_tooltip(*this, panels_.is_open() ? Glib::ustring{} : widget_->tooltip(), widget_->inward());
    // NFR-06: most bar widgets are a glyph; what their tooltip says is their name.
    set_accessible_label(*this, widget_->tooltip());
  }

} // namespace shelly::ui::bar
