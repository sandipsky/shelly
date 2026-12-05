#pragma once

#include "core/calendar.hpp"

#include <array>
#include <optional>
#include <string>
#include <string_view>

// Bikram Sambat (BS), the official calendar of Nepal, for the calendar popup (CLK-06,
// CLK-07): conversion to and from the Gregorian calendar (AD) and the month grid. Pure, so
// it is tested without a display.
//
// A BS month lasts from the sun's entry into one sign of the zodiac to its entry into the
// next, so its length (29 to 32 days) follows no rule; it is published year by year. The
// lengths come from a table of 2000 to 2090 BS (14 April 1943 to 13 April 2034), checked
// against three open-source tables and published calendars (D310, THIRD_PARTY_NOTICES.md).
// Outside it there is no BS date.
namespace shelly::bikram_sambat {

  inline constexpr int kFirstYear = 2000;
  inline constexpr int kLastYear = 2090;

  // A day of Bikram Sambat. Months run 1 (Baisakh) to 12 (Chaitra).
  struct Date {
    int year = kFirstYear;
    unsigned month = 1;
    unsigned day = 1;

    bool operator==(const Date&) const = default;
    auto operator<=>(const Date&) const = default;
  };

  // 29 to 32; nothing outside the table.
  [[nodiscard]] std::optional<unsigned> days_in_month(int year, unsigned month);

  // Nothing outside the table, or for a date that does not exist.
  [[nodiscard]] std::optional<Date> from_gregorian(const calendar::Date& date);
  [[nodiscard]] std::optional<calendar::Date> to_gregorian(const Date& date);

  // The names used in Nepal, in Latin letters: "Baisakh" to "Chaitra" (CLK-07).
  [[nodiscard]] std::string_view month_name(unsigned month);
  // "Mangsir 2083".
  [[nodiscard]] std::string month_title(int year, unsigned month);

  struct Cell {
    calendar::Date gregorian;
    Date date;
    bool in_month = false; // False for the days of the previous and next month.
  };

  // Six rows of seven, as the Gregorian grid (calendar::MonthGrid).
  struct MonthGrid {
    int year = kFirstYear;
    unsigned month = 1;
    int first_weekday = 1; // 0 = Sunday to 6 = Saturday: the weekday of each row's first column.
    int leading = 0;       // How many cells before the 1st belong to the previous month (0 to 6).
    std::array<Cell, 42> cells{};
    // The ISO 8601 week of each row's Thursday, 1 to 53.
    std::array<int, 6> week_numbers{};

    [[nodiscard]] int weekday_of_column(int column) const { return (first_weekday + column) % 7; }
  };

  // Whether the month can be drawn: it and the month before it are in the table. From
  // Jestha 2000 to Chaitra 2090.
  [[nodiscard]] bool can_show(int year, unsigned month);

  // Nothing where can_show() is false.
  [[nodiscard]] std::optional<MonthGrid> month_grid(int year, unsigned month, int first_weekday);

} // namespace shelly::bikram_sambat
