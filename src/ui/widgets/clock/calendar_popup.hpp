#pragma once

#include "core/calendar.hpp"
#include "core/config/store.hpp"
#include "core/scroll.hpp"
#include "services/time_service.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/panel.hpp"

#include <functional>
#include <gtkmm/button.h>
#include <gtkmm/label.h>
#include <gtkmm/stack.h>
#include <memory>
#include <sigc++/connection.h>
#include <vector>

namespace shelly::ui::bar {

  // The clock's calendar popup (CLK-04; docs/parity/calendar.md): the reference's month
  // card and nothing else (no events, accounts or reminders, D43).
  //
  //   - A date line ([widget.clock] date_format); clicking it returns to today.
  //   - Previous month, the month and year (also back to today), next month.
  //   - Weekday names from the locale, then six rows of seven days starting on the
  //     locale's first weekday; days of the neighbouring months dimmed. Optional ISO
  //     week numbers on the left (show_week_numbers).
  //   - Today is selected on opening; another day can be selected. A click on a day of
  //     the neighbouring month selects it and moves there. A right click opens the
  //     default calendar application.
  //   - Keyboard: arrows between days, Page Up and Page Down for months, Enter and Space
  //     select; the wheel moves one month per notch (DS-43).
  //
  // It follows the system's time zone, as the reference does, and notices midnight on the
  // minute while it is open (NFR-02: nothing is watched once it closes).
  class CalendarPopup : public Panel {
  public:
    CalendarPopup(config::Store& config, services::TimeService& time, std::function<void()> close);
    ~CalendarPopup() override;
    CalendarPopup(const CalendarPopup&) = delete;
    CalendarPopup& operator=(const CalendarPopup&) = delete;

  private:
    // Shows the current month, sliding in from `direction` (-1 from the left, +1 from the
    // right, 0 without motion).
    void show_month(int direction);
    Gtk::Widget* build_month();
    void change_month(int delta, bool focus_grid);
    void go_today();
    void select(const calendar::Date& date);
    void refresh_heading();
    void on_tick();
    void open_calendar_app();
    void focus_day(unsigned day);

    config::Store& config_;
    std::function<void()> close_;
    calendar::Date today_;
    calendar::Date selected_;
    int year_ = 1970;
    unsigned month_ = 1;

    Gtk::Button heading_;
    Gtk::Label heading_label_;
    IconButton previous_;
    Gtk::Button title_;
    Gtk::Label title_label_;
    IconButton next_;
    Gtk::Stack pages_;
    // Day buttons of the page on show, by grid position.
    std::vector<Gtk::Button*> days_;
    ScrollStepper scroll_;

    std::unique_ptr<services::TimeService::Watch> watch_;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::ui::bar
