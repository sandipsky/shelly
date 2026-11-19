#include "ui/widgets/clock/clock_widget.hpp"

#include "core/time_format.hpp"
#include "ui/widgets/clock/calendar_popup.hpp"

#include <format>
#include <gtkmm/eventcontrollermotion.h>

namespace shelly::ui::bar {

  ClockWidget::ClockWidget(const Context& context)
      : BarWidget(context, "clock"), lines_(Gtk::Orientation::VERTICAL, 0) {
    add_css_class("shelly-clock");

    for (Gtk::Label* label : {&primary_, &secondary_}) {
      label->add_css_class("shelly-bar-text");
      label->set_justify(Gtk::Justification::CENTER);
      label->set_xalign(0.5F);
      lines_.append(*label);
    }
    primary_.add_css_class("shelly-clock-primary");
    secondary_.add_css_class("shelly-clock-secondary");
    lines_.set_valign(Gtk::Align::CENTER);
    lines_.set_halign(Gtk::Align::CENTER);
    append(lines_);

    // A tooltip with seconds in it only has to tick while it can be seen.
    const auto motion = Gtk::EventControllerMotion::create();
    motion->signal_enter().connect([this](double, double) {
      hovered_ = true;
      update_precision();
    });
    motion->signal_leave().connect([this] {
      hovered_ = false;
      update_precision();
    });
    add_controller(motion);

    for (const char* key :
         {"widget.clock.format", "widget.clock.vertical_format", "widget.clock.tooltip_format", "widget.clock.timezone",
          "widget.clock.font_weight"}) {
      watch(key, [this] { apply_settings(); });
    }

    // NFR-02: a hidden clock does not tick.
    watch("widget.clock.visible", [this] { sync_watch(); });
    apply_settings();
    sync_watch();
  }

  void ClockWidget::sync_watch() {
    const bool shown = settings().get_bool("widget.clock.visible");
    if (shown && !watch_) {
      watch_ = services().time.watch([this] { refresh(); });
      update_precision();
      refresh();
    } else if (!shown) {
      watch_.reset();
    }
  }

  void ClockWidget::primary_click() {
    config::Store& config = services().config;
    services::TimeService& time = services().time;
    ui::PanelManager& panels = services().panels;
    toggle_panel("calendar", [&config, &time, &panels] {
      return Gtk::make_managed<CalendarPopup>(config, time, [&panels] { panels.close(); });
    });
  }

  void ClockWidget::apply_settings() {
    format_ = settings().get_string("widget.clock.format");
    vertical_format_ = settings().get_string("widget.clock.vertical_format");
    tooltip_format_ = settings().get_string("widget.clock.tooltip_format");
    time_zone_ = settings().get_string("widget.clock.timezone");

    // CLK-02, CLK-03: 0 inherits the bar's weight; anything else is this widget's own.
    for (Gtk::Label* label : {&primary_, &secondary_}) {
      if (!weight_class_.empty()) {
        label->remove_css_class(weight_class_);
      }
    }
    const auto weight = settings().get_int("widget.clock.font_weight");
    weight_class_ = weight > 0 ? std::format("weight-{}", weight) : std::string{};
    for (Gtk::Label* label : {&primary_, &secondary_}) {
      if (!weight_class_.empty()) {
        label->add_css_class(weight_class_);
      }
    }

    update_precision();
    refresh();
  }

  void ClockWidget::update_precision() {
    // Both formats are tested whatever the bar's orientation, as in the reference.
    const bool label_seconds = time_format::shows_seconds(format_) || time_format::shows_seconds(vertical_format_);
    const bool tooltip_seconds = hovered_ && time_format::shows_seconds(tooltip_format_);
    if (watch_) {
      watch_->set_needs_seconds(label_seconds || tooltip_seconds);
    }
  }

  void ClockWidget::refresh() {
    const time_format::Moment moment = time_format::now(time_zone_);

    std::string first;
    std::string rest;
    if (on_vertical_bar()) {
      // BAR-12: the vertical format, or the format split so that 21:15 reads 21 over 15.
      first = vertical_format_.empty() ? time_format::split_for_vertical(time_format::format(format_, moment))
                                       : time_format::format(vertical_format_, moment);
    } else {
      const std::string text = time_format::format(format_, moment);
      const std::size_t line_break = text.find('\n');
      first = text.substr(0, line_break);
      if (line_break != std::string::npos) {
        rest = text.substr(line_break + 1);
      }
    }

    // Labels change only when their text does, so a tick that changes nothing costs nothing.
    if (primary_.get_text().raw() != first) {
      primary_.set_text(first);
    }
    if (secondary_.get_text().raw() != rest) {
      secondary_.set_text(rest);
    }
    const bool stacked = !rest.empty();
    secondary_.set_visible(stacked);
    if (stacked) {
      primary_.add_css_class("stacked");
    } else {
      primary_.remove_css_class("stacked");
    }

    // WGT-04. An emptied tooltip format means no tooltip, as in the reference.
    set_widget_tooltip(time_format::format(tooltip_format_, moment));
  }

} // namespace shelly::ui::bar
