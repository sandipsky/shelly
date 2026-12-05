#include "core/bikram_sambat.hpp"

#include <format>

namespace shelly::bikram_sambat {

  namespace {

    // Days in each month, Baisakh to Chaitra, of 2000 to 2090 BS (D310). Made from
    // nepali-datetime's and py-nepali's tables, which agree from 2000 to 2083 but for 2062,
    // and medic/bikram-sambat's, which agrees with them; 2062 is the reading of two of the
    // three. From 2084 on py-nepali repeats an old cycle and is not used: these years
    // follow medic/bikram-sambat and nepali-datetime, which agree but for 2087, where
    // medic/bikram-sambat and a published calendar agree. The published calendars of
    // 2084, 2085 and 2087 (englishtonepali.com) match. Years far ahead are forecasts until
    // the Panchanga committee publishes them.
    constexpr std::array<std::array<unsigned char, 12>, kLastYear - kFirstYear + 1> kMonthDays = {{
        {30, 32, 31, 32, 31, 30, 30, 30, 29, 30, 29, 31}, // 2000
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2001
        {31, 31, 32, 32, 31, 30, 30, 29, 30, 29, 30, 30}, // 2002
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2003
        {30, 32, 31, 32, 31, 30, 30, 30, 29, 30, 29, 31}, // 2004
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2005
        {31, 31, 32, 32, 31, 30, 30, 29, 30, 29, 30, 30}, // 2006
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2007
        {31, 31, 31, 32, 31, 31, 29, 30, 30, 29, 29, 31}, // 2008
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2009
        {31, 31, 32, 32, 31, 30, 30, 29, 30, 29, 30, 30}, // 2010
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2011
        {31, 31, 31, 32, 31, 31, 29, 30, 30, 29, 30, 30}, // 2012
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2013
        {31, 31, 32, 32, 31, 30, 30, 29, 30, 29, 30, 30}, // 2014
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2015
        {31, 31, 31, 32, 31, 31, 29, 30, 30, 29, 30, 30}, // 2016
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2017
        {31, 32, 31, 32, 31, 30, 30, 29, 30, 29, 30, 30}, // 2018
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 30, 29, 31}, // 2019
        {31, 31, 31, 32, 31, 31, 30, 29, 30, 29, 30, 30}, // 2020
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2021
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 30}, // 2022
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 30, 29, 31}, // 2023
        {31, 31, 31, 32, 31, 31, 30, 29, 30, 29, 30, 30}, // 2024
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2025
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2026
        {30, 32, 31, 32, 31, 30, 30, 30, 29, 30, 29, 31}, // 2027
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2028
        {31, 31, 32, 31, 32, 30, 30, 29, 30, 29, 30, 30}, // 2029
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2030
        {30, 32, 31, 32, 31, 30, 30, 30, 29, 30, 29, 31}, // 2031
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2032
        {31, 31, 32, 32, 31, 30, 30, 29, 30, 29, 30, 30}, // 2033
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2034
        {30, 32, 31, 32, 31, 31, 29, 30, 30, 29, 29, 31}, // 2035
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2036
        {31, 31, 32, 32, 31, 30, 30, 29, 30, 29, 30, 30}, // 2037
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2038
        {31, 31, 31, 32, 31, 31, 29, 30, 30, 29, 30, 30}, // 2039
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2040
        {31, 31, 32, 32, 31, 30, 30, 29, 30, 29, 30, 30}, // 2041
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2042
        {31, 31, 31, 32, 31, 31, 29, 30, 30, 29, 30, 30}, // 2043
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2044
        {31, 32, 31, 32, 31, 30, 30, 29, 30, 29, 30, 30}, // 2045
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2046
        {31, 31, 31, 32, 31, 31, 30, 29, 30, 29, 30, 30}, // 2047
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2048
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 30}, // 2049
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 30, 29, 31}, // 2050
        {31, 31, 31, 32, 31, 31, 30, 29, 30, 29, 30, 30}, // 2051
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2052
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 30}, // 2053
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 30, 29, 31}, // 2054
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2055
        {31, 31, 32, 31, 32, 30, 30, 29, 30, 29, 30, 30}, // 2056
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2057
        {30, 32, 31, 32, 31, 30, 30, 30, 29, 30, 29, 31}, // 2058
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2059
        {31, 31, 32, 32, 31, 30, 30, 29, 30, 29, 30, 30}, // 2060
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2061
        {30, 32, 31, 32, 31, 31, 29, 30, 29, 30, 29, 31}, // 2062
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2063
        {31, 31, 32, 32, 31, 30, 30, 29, 30, 29, 30, 30}, // 2064
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2065
        {31, 31, 31, 32, 31, 31, 29, 30, 30, 29, 29, 31}, // 2066
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2067
        {31, 31, 32, 32, 31, 30, 30, 29, 30, 29, 30, 30}, // 2068
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2069
        {31, 31, 31, 32, 31, 31, 29, 30, 30, 29, 30, 30}, // 2070
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2071
        {31, 32, 31, 32, 31, 30, 30, 29, 30, 29, 30, 30}, // 2072
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 31}, // 2073
        {31, 31, 31, 32, 31, 31, 30, 29, 30, 29, 30, 30}, // 2074
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2075
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 30}, // 2076
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 30, 29, 31}, // 2077
        {31, 31, 31, 32, 31, 31, 30, 29, 30, 29, 30, 30}, // 2078
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2079
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 29, 30, 30}, // 2080
        {31, 32, 31, 32, 31, 30, 30, 30, 29, 30, 29, 31}, // 2081
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2082
        {31, 31, 32, 31, 31, 31, 30, 29, 30, 29, 30, 30}, // 2083
        {31, 31, 32, 31, 31, 30, 30, 30, 29, 30, 30, 30}, // 2084
        {31, 32, 31, 32, 30, 31, 30, 30, 29, 30, 30, 30}, // 2085
        {30, 32, 31, 32, 31, 30, 30, 30, 29, 30, 30, 30}, // 2086
        {31, 31, 32, 31, 31, 31, 30, 30, 29, 30, 30, 30}, // 2087
        {30, 31, 32, 32, 30, 31, 30, 30, 29, 30, 30, 30}, // 2088
        {30, 32, 31, 32, 31, 30, 30, 30, 29, 30, 30, 30}, // 2089
        {30, 32, 31, 32, 31, 30, 30, 30, 29, 30, 30, 30}, // 2090
    }};

    // 1 Baisakh 2000 BS.
    constexpr calendar::Date kEpoch{1943, 4, 14};

    constexpr std::array<std::string_view, 12> kMonthNames = {
        "Baisakh", "Jestha",  "Asar",  "Shrawan", "Bhadra", "Asoj",
        "Kartik",  "Mangsir", "Poush", "Magh",    "Falgun", "Chaitra",
    };

    bool in_table(int year, unsigned month) {
      return year >= kFirstYear && year <= kLastYear && month >= 1 && month <= 12;
    }

    unsigned length(int year, unsigned month) {
      return kMonthDays[static_cast<std::size_t>(year - kFirstYear)][month - 1];
    }

  } // namespace

  std::optional<unsigned> days_in_month(int year, unsigned month) {
    if (!in_table(year, month)) {
      return std::nullopt;
    }
    return length(year, month);
  }

  std::optional<Date> from_gregorian(const calendar::Date& date) {
    int remaining = calendar::days_between(kEpoch, date);
    if (remaining < 0) {
      return std::nullopt;
    }
    for (int year = kFirstYear; year <= kLastYear; ++year) {
      for (unsigned month = 1; month <= 12; ++month) {
        const int days = static_cast<int>(length(year, month));
        if (remaining < days) {
          return Date{year, month, static_cast<unsigned>(remaining) + 1};
        }
        remaining -= days;
      }
    }
    return std::nullopt;
  }

  std::optional<calendar::Date> to_gregorian(const Date& date) {
    if (!in_table(date.year, date.month) || date.day < 1 || date.day > length(date.year, date.month)) {
      return std::nullopt;
    }
    int offset = static_cast<int>(date.day) - 1;
    for (int year = kFirstYear; year <= date.year; ++year) {
      const unsigned months = year < date.year ? 12 : date.month - 1;
      for (unsigned month = 1; month <= months; ++month) {
        offset += static_cast<int>(length(year, month));
      }
    }
    return calendar::add_days(kEpoch, offset);
  }

  std::string_view month_name(unsigned month) {
    return month >= 1 && month <= 12 ? kMonthNames[month - 1] : std::string_view{};
  }

  std::string month_title(int year, unsigned month) { return std::format("{} {}", month_name(month), year); }

  bool can_show(int year, unsigned month) {
    const calendar::Date previous = calendar::add_months(year, month, -1);
    return in_table(year, month) && in_table(previous.year, previous.month);
  }

  std::optional<MonthGrid> month_grid(int year, unsigned month, int first_weekday) {
    if (!can_show(year, month)) {
      return std::nullopt;
    }
    MonthGrid grid;
    grid.year = year;
    grid.month = month;
    grid.first_weekday = ((first_weekday % 7) + 7) % 7;

    const calendar::Date first = *to_gregorian(Date{year, month, 1});
    grid.leading = (calendar::weekday(first) - grid.first_weekday + 7) % 7;
    const calendar::Date before = calendar::add_months(year, month, -1);
    const calendar::Date after = calendar::add_months(year, month, 1);
    const unsigned before_days = length(before.year, before.month);
    const unsigned days = length(year, month);

    for (std::size_t index = 0; index < grid.cells.size(); ++index) {
      const int offset = static_cast<int>(index) - grid.leading; // Days after the 1st.
      Cell& cell = grid.cells[index];
      cell.gregorian = calendar::add_days(first, offset);
      if (offset < 0) {
        cell.date = Date{before.year, before.month, static_cast<unsigned>(static_cast<int>(before_days) + offset + 1)};
      } else if (offset < static_cast<int>(days)) {
        cell.date = Date{year, month, static_cast<unsigned>(offset) + 1};
        cell.in_month = true;
      } else {
        // The next month starts at 1 whatever its length, so 2091 needs no table.
        cell.date = Date{after.year, after.month, static_cast<unsigned>(offset - static_cast<int>(days)) + 1};
      }
    }

    // Each row carries the ISO week of its Thursday column, as the Gregorian grid.
    const int thursday_column = (4 - grid.first_weekday + 7) % 7;
    for (std::size_t row = 0; row < grid.week_numbers.size(); ++row) {
      grid.week_numbers[row] =
          calendar::iso_week(grid.cells[row * 7 + static_cast<std::size_t>(thursday_column)].gregorian);
    }
    return grid;
  }

} // namespace shelly::bikram_sambat
