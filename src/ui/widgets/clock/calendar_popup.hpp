#pragma once

#include "core/calendar.hpp"
#include "core/config/store.hpp"
#include "core/scroll.hpp"
#include "services/time_service.hpp"
#include "ui/components/card.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/panel.hpp"
#include "ui/components/segmented.hpp"

#include <functional>
#include <gtkmm/button.h>
#include <gtkmm/label.h>
#include <gtkmm/stack.h>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <vector>

namespace shelly::ui::bar {

  // The clock's calendar popup (CLK-04; docs/parity/calendar.md): the reference's month
  // card without its date line (D261) and nothing else (no events, accounts or
  // reminders, D43), laid out as D309 has it.
  //
  //   - The month and year with the other calendar's months under them (a click returns to
  //     today), then previous and next month.
  //   - In a card: weekday names from the locale, then six rows of seven days starting on
  //     the locale's first weekday; days of the neighbouring months dimmed. Optional ISO
  //     week numbers on the left (show_week_numbers).
  //   - AD or BS (Bikram Sambat) below the card (CLK-06): it opens on widget.clock.calendar
  //     (CLK-05), and the switch lasts until the popup closes. In BS each day also shows
  //     its AD day (CLK-07).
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
    enum class System { Ad, Bs };

    // A month of the calendar on show: AD, or BS.
    struct Month {
      int year = 1970;
      unsigned month = 1;
    };

    // One day button of the page on show.
    struct DayButton {
      Gtk::Button* button = nullptr;
      unsigned day = 1; // In the calendar on show.
      bool in_month = false;
    };

    // Shows the current month, sliding in from `direction` (-1 from the left, +1 from the
    // right, 0 without motion).
    void show_month(int direction);
    Gtk::Widget* build_month();
    void change_month(int delta, bool focus_grid);
    void go_today();
    void select(const calendar::Date& date);
    void on_tick();
    void open_calendar_app();
    void focus_day(unsigned day);
    void set_system(System system);

    // The month of `date` in `system`; nothing for a BS month that cannot be drawn
    // (bikram_sambat::can_show), so the popup never moves to one.
    [[nodiscard]] static std::optional<Month> month_of(System system, const calendar::Date& date);
    // Whether the month `delta` months from the one on show can be shown.
    [[nodiscard]] bool can_step(int delta) const;
    [[nodiscard]] bool showing(const calendar::Date& date) const;
    // The other calendar's months that the month on show covers: "Kartik – Mangsir 2083".
    [[nodiscard]] std::string span_text() const;

    config::Store& config_;
    std::function<void()> close_;
    calendar::Date today_;
    calendar::Date selected_;
    System system_ = System::Ad;
    int year_ = 1970;
    unsigned month_ = 1;

    Gtk::Button title_;
    Gtk::Box title_box_;
    Gtk::Label title_label_;
    Gtk::Label span_label_;
    IconButton previous_;
    IconButton next_;
    Card card_;
    Gtk::Stack pages_;
    Segmented system_switch_;
    // Day buttons of the page on show, by grid position.
    std::vector<DayButton> days_;
    ScrollStepper scroll_;

    std::unique_ptr<services::TimeService::Watch> watch_;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::ui::bar
