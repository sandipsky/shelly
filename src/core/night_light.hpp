#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>

// The pure part of night light (§6.10, NL-03 to NL-11; docs/parity/nightlight.md): the
// day-and-night schedule, sunrise and sunset from coordinates, the one-hour fade centred on
// each boundary, and the gamma ramp of a colour temperature. Times come from the caller,
// so the maths is tested without a clock (TEST-01).
//
// Ported from the reference's src/system/day_night_schedule.cpp and gamma_service.cpp,
// Noctalia 5.5.0, Copyright (c) 2026 noctalia-dev, MIT licence (THIRD_PARTY_NOTICES.md).
namespace shelly::night_light {

  // NL-03, NL-04: the temperatures the colour maths accepts, and the least gap between day
  // and night (the reference's NightLightConfig).
  inline constexpr int kTemperatureMin = 1000;
  inline constexpr int kTemperatureMax = 10000;
  inline constexpr int kTemperatureGap = 100;

  // NL-10: the fade lasts an hour, centred on the boundary.
  inline constexpr std::int64_t kRampMs = 60LL * 60 * 1000;
  // The schedule is looked at again at the next boundary, or after this long.
  inline constexpr std::int64_t kRecheckMs = 60LL * 1000;

  struct Temperatures {
    int day = 6500;
    int night = 4000;

    bool operator==(const Temperatures&) const = default;
  };

  // The reference's rule for config values: both clamped to the accepted range; when day
  // does not lead night by the gap, night is pulled down to day - gap, and if that falls
  // below the minimum, night is the minimum and day the minimum plus the gap.
  [[nodiscard]] Temperatures effective_temperatures(int day, int night);

  // Settings keeps the gap while one slider is dragged past the other (the reference's
  // linkedCommit): the day slider (`day` true) or the night one moved to `value`; returns
  // both temperatures to write.
  [[nodiscard]] Temperatures linked_temperatures(Temperatures current, bool day, int value);

  // The local time a schedule is evaluated at.
  struct LocalTime {
    int day_of_year = 0;           // 0-based, as tm_yday.
    int minute = 0;                // Of the day, 0 to 1439.
    int second = 0;                // 0 to 59.
    std::int64_t utc_offset_s = 0; // East of UTC, as tm_gmtoff.
  };

  // `now` in the system's time zone (localtime_r).
  [[nodiscard]] LocalTime local_time(std::chrono::system_clock::time_point now);

  // Sunrise and sunset in minutes after local midnight, 0 to 1439. {0, 0} is polar night
  // (the sun does not rise), {0, 1440} polar day (it does not set).
  struct SolarTimes {
    int sunrise = 0;
    int sunset = 0;

    [[nodiscard]] bool polar_night() const { return sunrise == 0 && sunset == 0; }
    [[nodiscard]] bool polar_day() const { return sunrise == 0 && sunset == 1440; }
    bool operator==(const SolarTimes&) const = default;
  };

  // NOAA's approximation with the zenith 90.833 degrees, for the day of `local` and its
  // UTC offset (NL-11: computed locally, no network).
  [[nodiscard]] SolarTimes solar_times(double latitude, double longitude, const LocalTime& local);

  // "HH:MM", 00:00 to 23:59, as minutes after midnight; nothing otherwise.
  [[nodiscard]] std::optional<int> clock_minutes(std::string_view text);

  // What the schedule follows (NL-05, NL-06, NL-11).
  struct Schedule {
    bool custom = false;  // [location] custom_schedule: fixed times.
    int night_starts = 0; // sunset, minutes after midnight (custom only).
    int day_starts = 0;   // sunrise, minutes after midnight (custom only).
    std::optional<double> latitude;
    std::optional<double> longitude;

    // Custom times, or both coordinates. Without either there is no schedule (NL-11).
    [[nodiscard]] bool usable() const { return custom || (latitude && longitude); }
  };

  struct Phase {
    bool night = false;
    std::int64_t until_boundary_ms = 0; // Until the next sunrise or sunset; at least 1 s.
    std::int64_t since_boundary_ms = 0; // Since the last one.
  };

  // The phase at `local`. Without a usable schedule: day, and a look again in an hour.
  [[nodiscard]] Phase evaluate(const Schedule& schedule, const LocalTime& local);

  // The temperature to apply (NL-10). `kelvin` is nothing when none applies: no usable
  // schedule and no force.
  struct Target {
    std::optional<int> kelvin;
    bool transitioning = false; // Inside the fade: the target drifts with the clock.

    bool operator==(const Target&) const = default;
  };

  [[nodiscard]] Target target(const Schedule& schedule, bool force, Temperatures temperatures, const LocalTime& local);

  // How often the temperature is uploaded during a fade: about one step of 50 K at a time,
  // at least 2 s apart and at most a quarter of the fade.
  [[nodiscard]] std::int64_t tick_interval_ms(Temperatures temperatures);

  // Tanner Helland's approximation of a black body's colour, Kelvin clamped to 1000 to
  // 10000; each channel 0 to 1.
  struct Rgb {
    double r = 1.0;
    double g = 1.0;
    double b = 1.0;
  };

  [[nodiscard]] Rgb kelvin_to_rgb(int kelvin);

  // The gamma ramp wlr-gamma-control takes: `size` red values, then green, then blue.
  void fill_ramp(std::uint16_t* ramp, std::uint32_t size, const Rgb& multipliers);

} // namespace shelly::night_light
