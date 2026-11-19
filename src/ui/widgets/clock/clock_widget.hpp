#pragma once

#include "ui/bar/bar_widget.hpp"

#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <memory>
#include <string>

namespace shelly::ui::bar {

  // The clock (CLK-01 to CLK-03; docs/parity/clock.md).
  //
  // The four format settings are the reference's: `format`, `vertical_format`,
  // `tooltip_format` and `timezone`. On a horizontal bar a format with a line break
  // gives a smaller first line over a still smaller second one. On a vertical bar the
  // vertical format is used, or the format split at its colons and spaces.
  //
  // It wakes on the minute, or on the second while a format that is showing has
  // seconds in it, and never otherwise (NFR-02). A left click opens the calendar
  // popup near the widget (CLK-04, DS-44).
  class ClockWidget final : public BarWidget {
  public:
    explicit ClockWidget(const Context& context);

    void primary_click() override;

  private:
    void sync_watch();
    void apply_settings();
    void refresh();
    void update_precision();

    Gtk::Box lines_;
    Gtk::Label primary_;
    Gtk::Label secondary_;
    std::unique_ptr<services::TimeService::Watch> watch_;

    std::string format_;
    std::string vertical_format_;
    std::string tooltip_format_;
    std::string time_zone_;
    std::string weight_class_;
    bool hovered_ = false;
  };

} // namespace shelly::ui::bar
