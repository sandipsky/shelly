#include "core/calendar.hpp"

#include <chrono>
#include <ctime>
#include <format>

namespace shelly::calendar {

  namespace {

    using std::chrono::day;
    using std::chrono::month;
    using std::chrono::sys_days;
    using std::chrono::year;
    using std::chrono::year_month_day;

    sys_days to_days(const Date& date) { return sys_days{year{date.year} / month{date.month} / day{date.day}}; }

    Date from_days(sys_days days) {
      const year_month_day ymd{days};
      return Date{static_cast<int>(ymd.year()), static_cast<unsigned>(ymd.month()), static_cast<unsigned>(ymd.day())};
    }

    std::string run_strftime(const char* spec, const std::tm& fields) {
      char buffer[256];
      const std::size_t written = std::strftime(buffer, sizeof buffer, spec, &fields);
      return std::string(buffer, written);
    }

  } // namespace

  int weekday(const Date& date) { return static_cast<int>(std::chrono::weekday{to_days(date)}.c_encoding()); }

  int iso_week(const Date& date) {
    // ISO 8601: the week belongs to the year of its Thursday; week 1 holds 4 January.
    const sys_days days = to_days(date);
    const int iso_weekday = static_cast<int>(std::chrono::weekday{days}.iso_encoding()); // 1 = Monday
    const sys_days thursday = days + std::chrono::days{4 - iso_weekday};
    const year_month_day thursday_ymd{thursday};
    const sys_days first_of_year = sys_days{thursday_ymd.year() / std::chrono::January / 1};
    return static_cast<int>((thursday - first_of_year).count() / 7) + 1;
  }

  Date add_months(int year_number, unsigned month_number, int offset) {
    const int index = year_number * 12 + static_cast<int>(month_number) - 1 + offset;
    const int new_year = index >= 0 ? index / 12 : (index - 11) / 12;
    const int new_month = index - new_year * 12 + 1;
    return Date{new_year, static_cast<unsigned>(new_month), 1};
  }

  Date add_days(const Date& date, int days) { return from_days(to_days(date) + std::chrono::days{days}); }

  int days_between(const Date& from, const Date& to) { return static_cast<int>((to_days(to) - to_days(from)).count()); }

  MonthGrid month_grid(int year_number, unsigned month_number, int first_weekday) {
    MonthGrid grid;
    grid.year = year_number;
    grid.month = month_number;
    grid.first_weekday = ((first_weekday % 7) + 7) % 7;

    const Date first{year_number, month_number, 1};
    grid.leading = (weekday(first) - grid.first_weekday + 7) % 7;
    const sys_days start = to_days(first) - std::chrono::days{grid.leading};
    for (std::size_t index = 0; index < grid.cells.size(); ++index) {
      const Date date = from_days(start + std::chrono::days{static_cast<int>(index)});
      grid.cells[index] = Cell{date, date.year == year_number && date.month == month_number};
    }

    // Each row carries the ISO week of its Thursday column.
    const int thursday_column = (4 - grid.first_weekday + 7) % 7;
    for (std::size_t row = 0; row < grid.week_numbers.size(); ++row) {
      grid.week_numbers[row] = iso_week(grid.cells[row * 7 + static_cast<std::size_t>(thursday_column)].date);
    }
    return grid;
  }

  Date today() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    tzset();
    localtime_r(&now, &local);
    return Date{local.tm_year + 1900, static_cast<unsigned>(local.tm_mon + 1), static_cast<unsigned>(local.tm_mday)};
  }

  std::string weekday_abbreviation(int weekday_number) {
    std::tm fields{};
    fields.tm_wday = ((weekday_number % 7) + 7) % 7;
    fields.tm_mday = 1;
    return run_strftime("%a", fields);
  }

  std::string month_name(unsigned month_number) {
    std::tm fields{};
    fields.tm_year = 2000 - 1900;
    fields.tm_mon = static_cast<int>(month_number) - 1;
    fields.tm_mday = 1;
#ifdef __GLIBC__
    // The stand-alone month name, where the locale has one (Polish "listopad", not "listopada").
    return run_strftime("%OB", fields);
#else
    return run_strftime("%B", fields);
#endif
  }

  std::string month_title(int year_number, unsigned month_number) {
    return std::format("{} {}", month_name(month_number), year_number);
  }

} // namespace shelly::calendar
