#include "ui/components/tooltip.hpp"

#include "core/tokens.hpp"

#include <cairo.h>
#include <gdkmm/surface.h>
#include <glibmm/main.h>
#include <gtkmm/eventcontrollermotion.h>
#include <gtkmm/gestureclick.h>
#include <gtkmm/label.h>
#include <gtkmm/popover.h>
#include <vector>

namespace shelly::ui {

  void set_tooltip(Gtk::Widget& widget, const Glib::ustring& text) {
    // Text, not markup: titles and device names may contain '<' and '&'.
    widget.set_tooltip_text(text);
  }

  void clear_tooltip(Gtk::Widget& widget) { widget.set_has_tooltip(false); }

  namespace {

    // Where the helper of a widget is kept (object data, without a destroy notify: the
    // widget's ::destroy deletes it, see below).
    constexpr const char* kDataKey = "shelly-side-tooltip";

    // GTK's hover timeout, which DS-41 asks for ("about 500 ms").
    constexpr unsigned int kDelayMs = 500;
    // A tooltip shown less than this long ago makes the next one appear at once, as
    // GTK's browse mode and the reference do.
    constexpr gint64 kBrowseUs = 500 * 1000;
    // At most about the reference's 280 px at caption size; longer text wraps.
    constexpr int kMaxWidthChars = 50;

    gint64 browse_until_us = 0;

    class SideTooltip {
    public:
      explicit SideTooltip(Gtk::Widget& owner) : owner_(owner) {
        popover_.add_css_class("shelly-tooltip-popover");
        popover_.set_has_arrow(false);
        popover_.set_autohide(false); // No grab: the pointer and the keyboard stay where they are.
        popover_.set_can_focus(false);
        popover_.set_can_target(false);
        label_.set_wrap(true);
        label_.set_max_width_chars(kMaxWidthChars);
        label_.set_xalign(0.0F);
        popover_.set_child(label_);
        popover_.set_parent(owner_);
        // The tooltip takes no input, so a pointer passing over it is still over whatever
        // is below: it never steals a hover from the bar (auto-hide, BAR-14).
        connections_.push_back(popover_.signal_realize().connect([this] {
          if (const Glib::RefPtr<Gdk::Surface> surface = popover_.get_surface()) {
            cairo_region_t* nothing = cairo_region_create();
            gdk_surface_set_input_region(surface->gobj(), nothing);
            cairo_region_destroy(nothing);
          }
        }));

        motion_ = Gtk::EventControllerMotion::create();
        connections_.push_back(motion_->signal_enter().connect([this](double, double) {
          hovered_ = true;
          schedule();
        }));
        connections_.push_back(motion_->signal_leave().connect([this] {
          hovered_ = false;
          hide();
        }));
        owner_.add_controller(motion_);

        // A click hides it, as GTK's do. Capture phase and never claimed, so the click
        // still reaches the widget.
        click_ = Gtk::GestureClick::create();
        click_->set_button(0);
        click_->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
        connections_.push_back(click_->signal_pressed().connect([this](int, double, double) { hide(); }));
        owner_.add_controller(click_);
      }

      ~SideTooltip() {
        timer_.disconnect();
        for (sigc::connection& connection : connections_) {
          connection.disconnect();
        }
        popover_.unset_child();
        if (popover_.get_parent() != nullptr) {
          popover_.unparent();
        }
      }

      SideTooltip(const SideTooltip&) = delete;
      SideTooltip& operator=(const SideTooltip&) = delete;

      void set(const Glib::ustring& text, Gtk::PositionType side) {
        side_ = side;
        if (text == text_) {
          return;
        }
        text_ = text;
        if (text_.empty()) {
          hide();
        } else if (popover_.get_visible()) {
          label_.set_text(text_); // Replaced in place while it shows.
        } else if (hovered_ && !timer_.connected()) {
          schedule();
        }
      }

    private:
      void schedule() {
        timer_.disconnect();
        if (text_.empty()) {
          return;
        }
        if (g_get_monotonic_time() < browse_until_us) {
          show();
          return;
        }
        timer_ = Glib::signal_timeout().connect(
            [this] {
              timer_ = sigc::connection{}; // This source ends by returning false.
              show();
              return false;
            },
            kDelayMs
        );
      }

      void show() {
        if (text_.empty() || !hovered_ || !owner_.get_mapped()) {
          return;
        }
        label_.set_text(text_);
        popover_.set_position(side_);
        // 4 px from the widget, which spans the bar's thickness: 8 px from its pill, as
        // the reference measures it.
        constexpr int kGap = tokens::space_1;
        switch (side_) {
        case Gtk::PositionType::LEFT:
          popover_.set_offset(-kGap, 0);
          break;
        case Gtk::PositionType::RIGHT:
          popover_.set_offset(kGap, 0);
          break;
        case Gtk::PositionType::TOP:
          popover_.set_offset(0, -kGap);
          break;
        case Gtk::PositionType::BOTTOM:
          popover_.set_offset(0, kGap);
          break;
        }
        popover_.popup();
      }

      void hide() {
        timer_.disconnect();
        if (popover_.get_visible()) {
          popover_.popdown();
          browse_until_us = g_get_monotonic_time() + kBrowseUs;
        }
      }

      Gtk::Widget& owner_;
      Gtk::Popover popover_;
      Gtk::Label label_;
      Glib::RefPtr<Gtk::EventControllerMotion> motion_;
      Glib::RefPtr<Gtk::GestureClick> click_;
      Glib::ustring text_;
      Gtk::PositionType side_ = Gtk::PositionType::BOTTOM;
      bool hovered_ = false;
      sigc::connection timer_;
      std::vector<sigc::connection> connections_;
    };

  } // namespace

  void set_side_tooltip(Gtk::Widget& widget, const Glib::ustring& text, Gtk::PositionType side) {
    auto* tooltip = static_cast<SideTooltip*>(g_object_get_data(G_OBJECT(widget.gobj()), kDataKey));
    if (tooltip == nullptr) {
      if (text.empty()) {
        return;
      }
      tooltip = new SideTooltip(widget); // NOLINT(cppcoreguidelines-owning-memory): deleted on ::destroy.
      GObject* object = G_OBJECT(widget.gobj());
      g_object_set_data(object, kDataKey, tooltip);
      // The popover is a child of the widget: it has to go before GTK finalizes the
      // widget, so on ::destroy, not in a C++ destructor (D110).
      widget.signal_destroy().connect([object, tooltip] {
        g_object_set_data(object, kDataKey, nullptr);
        delete tooltip; // NOLINT(cppcoreguidelines-owning-memory)
      });
    }
    tooltip->set(text, side);
  }

} // namespace shelly::ui
