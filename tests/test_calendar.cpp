// CLK-04: the calendar popup's month grid (docs/parity/calendar.md, "Edge cases to test").

#include "core/calendar.hpp"

#include <catch2/catch_test_macros.hpp>

namespace calendar = shelly::calendar;
using calendar::Date;

namespace {

  constexpr int kSunday = 0;
  constexpr int kMonday = 1;

  int count_in_month(const calendar::MonthGrid& grid) {
    int count = 0;
    for (const calendar::Cell& cell : grid.cells) {
      count += cell.in_month ? 1 : 0;
    }
    return count;
  }

} // namespace

TEST_CASE("November 2026 starting on Monday", "[calendar]") {
  const calendar::MonthGrid grid = calendar::month_grid(2026, 11, kMonday);
  CHECK(grid.leading == 6);
  CHECK(grid.cells.front().date == Date{2026, 10, 26});
  CHECK_FALSE(grid.cells.front().in_month);
  CHECK(grid.cells[6].date == Date{2026, 11, 1});
  CHECK(count_in_month(grid) == 30);
  CHECK(grid.cells.back().date == Date{2026, 12, 6});
  CHECK(grid.week_numbers == std::array<int, 6>{44, 45, 46, 47, 48, 49});
  CHECK(grid.weekday_of_column(0) == kMonday);
  CHECK(grid.weekday_of_column(6) == kSunday);
}

TEST_CASE("November 2026 starting on Sunday", "[calendar]") {
  const calendar::MonthGrid grid = calendar::month_grid(2026, 11, kSunday);
  CHECK(grid.leading == 0);
  CHECK(grid.cells.front().date == Date{2026, 11, 1});
  CHECK(grid.cells.back().date == Date{2026, 12, 12});
  // Each row carries its Thursday's week.
  CHECK(grid.week_numbers == std::array<int, 6>{45, 46, 47, 48, 49, 50});
}

TEST_CASE("February, leap years and the turn of the year", "[calendar]") {
  // February 2026 starts on a Sunday.
  const calendar::MonthGrid sunday_first = calendar::month_grid(2026, 2, kSunday);
  CHECK(sunday_first.leading == 0);
  CHECK(count_in_month(sunday_first) == 28);
  CHECK(sunday_first.cells[28].date == Date{2026, 3, 1});
  CHECK(sunday_first.cells.back().date == Date{2026, 3, 14});

  const calendar::MonthGrid monday_first = calendar::month_grid(2026, 2, kMonday);
  CHECK(monday_first.leading == 6);
  CHECK(monday_first.cells.front().date == Date{2026, 1, 26});
  CHECK(monday_first.cells.back().date == Date{2026, 3, 8});

  CHECK(count_in_month(calendar::month_grid(2028, 2, kMonday)) == 29);

  const calendar::MonthGrid december = calendar::month_grid(2026, 12, kMonday);
  CHECK(december.leading == 1);
  CHECK(december.cells.front().date == Date{2026, 11, 30});
  CHECK(december.cells[32].date == Date{2027, 1, 1});
  CHECK(december.week_numbers[4] == 53);
  CHECK(december.week_numbers[5] == 1);

  const calendar::MonthGrid january = calendar::month_grid(2027, 1, kMonday);
  CHECK(january.cells.front().date == Date{2026, 12, 28});
  CHECK(january.week_numbers[0] == 53);
}

TEST_CASE("Months step across years", "[calendar]") {
  CHECK(calendar::add_months(2026, 12, 1) == Date{2027, 1, 1});
  CHECK(calendar::add_months(2027, 1, -1) == Date{2026, 12, 1});
  CHECK(calendar::add_months(2026, 11, -23) == Date{2024, 12, 1});
  CHECK(calendar::add_months(2026, 11, 0) == Date{2026, 11, 1});
}

TEST_CASE("Weekdays and ISO weeks", "[calendar]") {
  CHECK(calendar::weekday(Date{2026, 11, 17}) == 2); // A Tuesday.
  CHECK(calendar::iso_week(Date{2026, 11, 17}) == 47);
  CHECK(calendar::iso_week(Date{2021, 1, 3}) == 53);
  CHECK(calendar::iso_week(Date{2024, 12, 30}) == 1);
}
