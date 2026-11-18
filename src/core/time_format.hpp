#pragma once

#include <cstdint>
#include <ctime>
#include <string>
#include <string_view>

// Formatting a moment the way the reference's clock does (CLK-01,
// docs/parity/clock.md, "Format language").
//
// Ported from Noctalia v5.5.0, src/time/time_format.cpp.
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.
namespace shelly::time_format {

  // One moment in one time zone, broken down for strftime.
  struct Moment {
    std::tm fields{};               // tm_zone points into `zone_abbreviation`.
    std::int64_t epoch_seconds = 0; // Seconds since the Unix epoch.
    std::string zone_abbreviation;  // "CET", "UTC", ...

    Moment() = default;
    Moment(const Moment& other);
    Moment& operator=(const Moment& other);
  };

  // The moment `epoch_seconds` in the named IANA zone ("Europe/Berlin"), or in the
  // system's zone when the name is empty. A name the system does not know falls back to
  // the system's zone: the config layer has already reported it.
  [[nodiscard]] Moment moment_at(std::int64_t epoch_seconds, const std::string& time_zone);

  [[nodiscard]] Moment now(const std::string& time_zone);

  // Formats a moment.
  //
  //   %H:%M                  strftime tokens, bare
  //   {:%H:%M}               the same, wrapped as a C++ chrono field; several fields and
  //                          literal text between them are allowed: "{:%H:%M} on {:%A}"
  //   \n (backslash, n)      a line break
  //   %~A %~a %~B %~b %~h    the localised name with its first letter in upper case
  //
  // A format that is neither is tried as a std::format string. One that cannot be
  // formatted at all comes back as it is: the clock then shows the mistake.
  [[nodiscard]] std::string format(std::string_view format, const Moment& moment);

  // Whether a format shows seconds, which decides how often the clock has to wake up.
  [[nodiscard]] bool shows_seconds(std::string_view format);

  // The text for a vertical bar when no vertical format is set: every run of spaces,
  // tabs and colons becomes a line break, so "21:15" reads 21 over 15.
  [[nodiscard]] std::string split_for_vertical(std::string_view text);

  // The first day of the week in the user's locale (LC_TIME), 0 = Sunday to 6 =
  // Saturday. Monday where the C library does not say (CLK-04, docs/parity/calendar.md).
  [[nodiscard]] int locale_first_weekday();

  // A length of time for people: "45 s", "30 min", "1 h", "1 h 30 min", "1 h 0 min 5 s".
  // Only the units that are not zero, except that a smaller unit after a larger one keeps
  // the ones between. Used by steppers that edit seconds (WALL-02's slideshow interval).
  [[nodiscard]] std::string duration(std::int64_t seconds);

} // namespace shelly::time_format
