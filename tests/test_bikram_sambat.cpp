// CLK-06, CLK-07: Bikram Sambat dates for the calendar popup (D310). The fixed points come
// from outside the table: the epoch every source shares, the published calendars of 2084,
// 2085 and 2087 BS, medic/bikram-sambat's documented example, and the BS year's start.

#include "core/bikram_sambat.hpp"

#include <catch2/catch_test_macros.hpp>

namespace bs = shelly::bikram_sambat;
namespace calendar = shelly::calendar;
using calendar::Date;

namespace {

  constexpr int kSunday = 0;
  constexpr int kMonday = 1;
  constexpr int kWednesday = 3;

  void check_pair(const Date& gregorian, const bs::Date& date) {
    INFO(gregorian.year << "-" << gregorian.month << "-" << gregorian.day);
    CHECK(bs::from_gregorian(gregorian) == date);
    CHECK(bs::to_gregorian(date) == gregorian);
  }

} // namespace

TEST_CASE("Fixed points convert both ways", "[bikram_sambat]") {
  check_pair({1943, 4, 14}, {2000, 1, 1});  // The epoch of every table read.
  check_pair({2024, 7, 24}, {2081, 4, 9});  // medic/bikram-sambat's README.
  check_pair({2026, 4, 14}, {2083, 1, 1});  // New Year 2083.
  check_pair({2026, 12, 5}, {2083, 8, 19}); // The day this was written.
  // englishtonepali.com, the 1st of each month shown in full.
  check_pair({2027, 4, 14}, {2084, 1, 1});
  check_pair({2027, 5, 15}, {2084, 2, 1});
  check_pair({2027, 6, 15}, {2084, 3, 1});
  check_pair({2027, 7, 17}, {2084, 4, 1});
  check_pair({2027, 8, 17}, {2084, 5, 1});
  check_pair({2027, 9, 17}, {2084, 6, 1});
  check_pair({2028, 4, 13}, {2085, 1, 1});
  check_pair({2028, 7, 16}, {2085, 4, 1});
  check_pair({2028, 8, 17}, {2085, 5, 1});
  check_pair({2028, 9, 16}, {2085, 6, 1});
  check_pair({2030, 4, 14}, {2087, 1, 1});
  check_pair({2030, 9, 17}, {2087, 6, 1});
  CHECK(calendar::weekday({2027, 4, 14}) == kWednesday); // As the calendar shows it.
}

TEST_CASE("Every day of the table converts and comes back", "[bikram_sambat]") {
  const Date first{1943, 4, 14};
  const Date last = *bs::to_gregorian({bs::kLastYear, 12, *bs::days_in_month(bs::kLastYear, 12)});
  CHECK(last == Date{2034, 4, 13});
  std::optional<bs::Date> previous;
  for (Date day = first; day <= last; day = calendar::add_days(day, 1)) {
    const std::optional<bs::Date> date = bs::from_gregorian(day);
    REQUIRE(date.has_value());
    REQUIRE(bs::to_gregorian(*date) == day);
    if (previous) {
      // One day on, in the same month or on the 1st of the next.
      const bool same_month = date->year == previous->year && date->month == previous->month;
      REQUIRE((same_month ? date->day == previous->day + 1 : date->day == 1));
    }
    previous = date;
  }
}

TEST_CASE("Outside the table there is no BS date", "[bikram_sambat]") {
  CHECK_FALSE(bs::from_gregorian({1943, 4, 13}).has_value());
  CHECK_FALSE(bs::from_gregorian({2034, 4, 14}).has_value());
  CHECK_FALSE(bs::to_gregorian({1999, 12, 30}).has_value());
  CHECK_FALSE(bs::to_gregorian({2091, 1, 1}).has_value());
  CHECK_FALSE(bs::to_gregorian({2083, 13, 1}).has_value());
  CHECK_FALSE(bs::to_gregorian({2083, 8, 0}).has_value());
  CHECK_FALSE(bs::to_gregorian({2083, 8, 30}).has_value()); // Mangsir 2083 has 29 days.
  CHECK(bs::days_in_month(2083, 8) == 29u);
  CHECK_FALSE(bs::days_in_month(2091, 1).has_value());
}

TEST_CASE("Every year of the table is 365 or 366 days, its months 29 to 32", "[bikram_sambat]") {
  for (int year = bs::kFirstYear; year <= bs::kLastYear; ++year) {
    unsigned total = 0;
    for (unsigned month = 1; month <= 12; ++month) {
      const unsigned days = *bs::days_in_month(year, month);
      CHECK(days >= 29);
      CHECK(days <= 32);
      total += days;
    }
    INFO(year);
    CHECK((total == 365 || total == 366));
  }
}

TEST_CASE("Month names and titles", "[bikram_sambat]") {
  CHECK(bs::month_name(1) == "Baisakh");
  CHECK(bs::month_name(8) == "Mangsir");
  CHECK(bs::month_name(12) == "Chaitra");
  CHECK(bs::month_name(13).empty());
  CHECK(bs::month_title(2083, 8) == "Mangsir 2083");
}

TEST_CASE("Mangsir 2083 starting on Sunday", "[bikram_sambat]") {
  const std::optional<bs::MonthGrid> grid = bs::month_grid(2083, 8, kSunday);
  REQUIRE(grid.has_value());
  // 1 Mangsir is Tuesday 17 November 2026: two days of Kartik (30 days) before it.
  CHECK(grid->leading == 2);
  CHECK(grid->cells[0].date == bs::Date{2083, 7, 29});
  CHECK(grid->cells[0].gregorian == Date{2026, 11, 15});
  CHECK_FALSE(grid->cells[0].in_month);
  CHECK(grid->cells[2].date == bs::Date{2083, 8, 1});
  CHECK(grid->cells[2].gregorian == Date{2026, 11, 17});
  CHECK(grid->cells[2].in_month);
  // Today, 19 Mangsir.
  CHECK(grid->cells[20].date == bs::Date{2083, 8, 19});
  CHECK(grid->cells[20].gregorian == Date{2026, 12, 5});
  // 29 days, then Poush from its 1st.
  CHECK(grid->cells[30].date == bs::Date{2083, 8, 29});
  CHECK(grid->cells[31].date == bs::Date{2083, 9, 1});
  CHECK_FALSE(grid->cells[31].in_month);
  int in_month = 0;
  for (const bs::Cell& cell : grid->cells) {
    in_month += cell.in_month ? 1 : 0;
  }
  CHECK(in_month == 29);
  CHECK(grid->weekday_of_column(0) == kSunday);
  // The Gregorian grid of the same first weekday gives the same ISO weeks for the same rows.
  CHECK(grid->week_numbers[0] == calendar::iso_week(Date{2026, 11, 19}));
}

TEST_CASE("The grid's cells are consecutive days in both calendars", "[bikram_sambat]") {
  const std::optional<bs::MonthGrid> grid = bs::month_grid(2084, 1, kMonday);
  REQUIRE(grid.has_value());
  for (std::size_t index = 1; index < grid->cells.size(); ++index) {
    CHECK(calendar::days_between(grid->cells[index - 1].gregorian, grid->cells[index].gregorian) == 1);
    CHECK(bs::from_gregorian(grid->cells[index].gregorian) == grid->cells[index].date);
  }
}

TEST_CASE("The grid needs the month and the one before it", "[bikram_sambat]") {
  CHECK_FALSE(bs::can_show(2000, 1)); // Chaitra 1999 is not in the table.
  CHECK(bs::can_show(2000, 2));
  CHECK(bs::can_show(2090, 12));
  CHECK_FALSE(bs::can_show(2091, 1));
  CHECK_FALSE(bs::month_grid(2000, 1, kSunday).has_value());
  // Chaitra 2090's trailing days are Baisakh 2091, counted from its 1st.
  const std::optional<bs::MonthGrid> last = bs::month_grid(2090, 12, kSunday);
  REQUIRE(last.has_value());
  CHECK(last->cells.back().date.year == 2091);
  CHECK(last->cells.back().date.month == 1u);
}

TEST_CASE("Adding days and counting them", "[calendar]") {
  CHECK(calendar::add_days({2026, 12, 31}, 1) == Date{2027, 1, 1});
  CHECK(calendar::add_days({2028, 3, 1}, -1) == Date{2028, 2, 29});
  CHECK(calendar::days_between({2026, 12, 5}, {2026, 12, 25}) == 20);
  CHECK(calendar::days_between({2026, 12, 25}, {2026, 12, 5}) == -20);
}
