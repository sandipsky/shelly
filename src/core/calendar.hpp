#pragma once

#include <array>
#include <string>

// The month grid of the calendar popup (CLK-04; docs/parity/calendar.md, "The month
// grid"). Pure, so it is tested without a display.
//
// Ported from Noctalia v5.5.0, src/shell/calendar/calendar_view.cpp (rebuildMonth).
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.
namespace shelly::calendar {

  // A day of the Gregorian calendar.
  struct Date {
    int year = 1970;
    unsigned month = 1; // 1 to 12
    unsigned day = 1;   // 1 to 31

    bool operator==(const Date&) const = default;
    auto operator<=>(const Date&) const = default;
  };

  struct Cell {
    Date date;
    bool in_month = false; // False for the days of the previous and next month.
  };

  // Always six rows of seven, whatever the month (as the reference).
  struct MonthGrid {
    int year = 1970;
    unsigned month = 1;
    int first_weekday = 1; // 0 = Sunday to 6 = Saturday: the weekday of each row's first column.
    int leading = 0;       // How many cells before the 1st belong to the previous month (0 to 6).
    std::array<Cell, 42> cells{};
    // The ISO 8601 week of each row's Thursday, 1 to 53.
    std::array<int, 6> week_numbers{};

    // The weekday of column `column` (0 = Sunday to 6 = Saturday).
    [[nodiscard]] int weekday_of_column(int column) const { return (first_weekday + column) % 7; }
  };

  [[nodiscard]] MonthGrid month_grid(int year, unsigned month, int first_weekday);

  // The month `offset` months after year/month (negative goes back), across years.
  [[nodiscard]] Date add_months(int year, unsigned month, int offset);

  // The day `days` days after `date` (negative goes back).
  [[nodiscard]] Date add_days(const Date& date, int days);
  // How many days `to` is after `from`; negative when it is before.
  [[nodiscard]] int days_between(const Date& from, const Date& to);

  // 0 = Sunday to 6 = Saturday.
  [[nodiscard]] int weekday(const Date& date);

  // ISO 8601 week number, 1 to 53.
  [[nodiscard]] int iso_week(const Date& date);

  // Today in the system's time zone.
  [[nodiscard]] Date today();

  // Names in the user's locale (LC_TIME): the abbreviated weekday ("Mon", "Di"), the
  // stand-alone month name ("November"), and that name with the year ("November 2026").
  [[nodiscard]] std::string weekday_abbreviation(int weekday);
  [[nodiscard]] std::string month_name(unsigned month);
  [[nodiscard]] std::string month_title(int year, unsigned month);

} // namespace shelly::calendar
