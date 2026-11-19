// Ported from Noctalia 5.5.0, src/system/day_night_schedule.cpp and
// src/system/gamma_service.cpp. Copyright (c) 2026 noctalia-dev. MIT licence; see
// THIRD_PARTY_NOTICES.md.

#include "core/night_light.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <numbers>

namespace shelly::night_light {

  namespace {

    constexpr int kMinutesPerDay = 1440;
    constexpr std::int64_t kMsPerMinute = 60 * 1000;
    constexpr std::int64_t kMsPerSecond = 1000;
    // The reference looks again in an hour when there is no boundary today.
    constexpr std::int64_t kNoBoundaryMs = 60 * kMsPerMinute;
    constexpr int kTargetStepKelvin = 50;
    constexpr std::int64_t kMinTickMs = 2000;

    std::int64_t since_boundary_ms(int now_minute, int now_second, int last_boundary) {
      int since = now_minute - last_boundary;
      if (since < 0) {
        since += kMinutesPerDay;
      }
      return since * kMsPerMinute + now_second * kMsPerSecond;
    }

    // Night between `night_starts` and `day_starts`, either way round midnight.
    Phase phase_between(int night_starts, int day_starts, const LocalTime& local, bool starts_before_end) {
      const int now = local.minute;
      const bool night =
          starts_before_end ? (now >= night_starts && now < day_starts) : (now >= night_starts || now < day_starts);
      const int next = night ? day_starts : night_starts;
      int until = next - now;
      if (until <= 0) {
        until += kMinutesPerDay;
      }
      const std::int64_t until_ms = until * kMsPerMinute - local.second * kMsPerSecond;
      return Phase{
          .night = night,
          .until_boundary_ms = std::max<std::int64_t>(until_ms, kMsPerSecond),
          .since_boundary_ms = since_boundary_ms(now, local.second, night ? night_starts : day_starts),
      };
    }

  } // namespace

  Temperatures effective_temperatures(int day, int night) {
    Temperatures out{
        std::clamp(day, kTemperatureMin, kTemperatureMax), std::clamp(night, kTemperatureMin, kTemperatureMax)
    };
    if (out.day - out.night >= kTemperatureGap) {
      return out;
    }
    out.night = out.day - kTemperatureGap;
    if (out.night < kTemperatureMin) {
      out.night = kTemperatureMin;
      out.day = kTemperatureMin + kTemperatureGap;
    }
    return out;
  }

  Temperatures linked_temperatures(Temperatures current, bool day, int value) {
    const int moved = std::clamp(value, kTemperatureMin, kTemperatureMax);
    Temperatures out = current;
    if (day) {
      out.day = moved;
      if (moved - kTemperatureGap < current.night) {
        out.night = std::max(kTemperatureMin, moved - kTemperatureGap);
        if (out.night + kTemperatureGap > moved) {
          out.day = std::min(kTemperatureMax, out.night + kTemperatureGap);
        }
      }
      return out;
    }
    out.night = moved;
    if (current.day - kTemperatureGap < moved) {
      out.day = std::min(kTemperatureMax, moved + kTemperatureGap);
      if (out.day - kTemperatureGap < moved) {
        out.night = std::max(kTemperatureMin, out.day - kTemperatureGap);
      }
    }
    return out;
  }

  LocalTime local_time(std::chrono::system_clock::time_point now) {
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
    ::localtime_r(&t, &local);
    return LocalTime{
        .day_of_year = local.tm_yday,
        .minute = local.tm_hour * 60 + local.tm_min,
        .second = std::min(local.tm_sec, 59), // A leap second counts as the minute's last.
        .utc_offset_s = static_cast<std::int64_t>(local.tm_gmtoff),
    };
  }

  SolarTimes solar_times(double latitude, double longitude, const LocalTime& local) {
    constexpr double kPi = std::numbers::pi;
    const auto day_of_year = static_cast<double>(local.day_of_year + 1);
    const double fractional_year = 2.0 * kPi / 365.0 * (day_of_year - 1.0);

    const double equation_of_time = 229.18
        * (0.000075
           + 0.001868 * std::cos(fractional_year)
           - 0.032077 * std::sin(fractional_year)
           - 0.014615 * std::cos(2.0 * fractional_year)
           - 0.040849 * std::sin(2.0 * fractional_year));
    const double declination = 0.006918
        - 0.399912 * std::cos(fractional_year)
        + 0.070257 * std::sin(fractional_year)
        - 0.006758 * std::cos(2.0 * fractional_year)
        + 0.000907 * std::sin(2.0 * fractional_year)
        - 0.002697 * std::cos(3.0 * fractional_year)
        + 0.00148 * std::sin(3.0 * fractional_year);

    constexpr double kSunriseZenith = 90.833 * kPi / 180.0;
    const double latitude_rad = latitude * kPi / 180.0;
    const double hour_angle_arg = std::cos(kSunriseZenith) / (std::cos(latitude_rad) * std::cos(declination))
        - std::tan(latitude_rad) * std::tan(declination);

    if (hour_angle_arg > 1.0) {
      return SolarTimes{.sunrise = 0, .sunset = 0};
    }
    if (hour_angle_arg < -1.0) {
      return SolarTimes{.sunrise = 0, .sunset = kMinutesPerDay};
    }

    const double hour_angle_deg = std::acos(std::clamp(hour_angle_arg, -1.0, 1.0)) * 180.0 / kPi;
    const double zone_offset_min = static_cast<double>(local.utc_offset_s) / 60.0;
    const double solar_noon_min = 720.0 - 4.0 * longitude - equation_of_time + zone_offset_min;

    const auto normalize = [](double minutes) {
      int rounded = static_cast<int>(std::round(minutes));
      rounded %= kMinutesPerDay;
      if (rounded < 0) {
        rounded += kMinutesPerDay;
      }
      return rounded;
    };
    return SolarTimes{
        .sunrise = normalize(solar_noon_min - hour_angle_deg * 4.0),
        .sunset = normalize(solar_noon_min + hour_angle_deg * 4.0),
    };
  }

  std::optional<int> clock_minutes(std::string_view text) {
    if (text.size() != 5 || text[2] != ':') {
      return std::nullopt;
    }
    for (const std::size_t i : {0U, 1U, 3U, 4U}) {
      if (text[i] < '0' || text[i] > '9') {
        return std::nullopt;
      }
    }
    const int hour = (text[0] - '0') * 10 + (text[1] - '0');
    const int minute = (text[3] - '0') * 10 + (text[4] - '0');
    if (hour > 23 || minute > 59) {
      return std::nullopt;
    }
    return hour * 60 + minute;
  }

  Phase evaluate(const Schedule& schedule, const LocalTime& local) {
    if (schedule.custom) {
      // night_starts < day_starts: the night is inside one calendar day (01:00 to 05:00).
      return phase_between(
          schedule.night_starts, schedule.day_starts, local, schedule.night_starts < schedule.day_starts
      );
    }
    if (!schedule.latitude || !schedule.longitude) {
      return Phase{.night = false, .until_boundary_ms = kNoBoundaryMs, .since_boundary_ms = kNoBoundaryMs};
    }
    const SolarTimes times = solar_times(*schedule.latitude, *schedule.longitude, local);
    if (times.polar_night()) {
      return Phase{.night = true, .until_boundary_ms = kNoBoundaryMs, .since_boundary_ms = kNoBoundaryMs};
    }
    if (times.polar_day()) {
      return Phase{.night = false, .until_boundary_ms = kNoBoundaryMs, .since_boundary_ms = kNoBoundaryMs};
    }
    // Sunset after sunrise in local minutes (the usual case): night wraps round midnight.
    return phase_between(times.sunset, times.sunrise, local, times.sunset <= times.sunrise);
  }

  Target target(const Schedule& schedule, bool force, Temperatures temperatures, const LocalTime& local) {
    const int day = temperatures.day;
    const int night = temperatures.night;
    if (day <= night) {
      return {};
    }
    if (force) {
      return Target{.kelvin = night, .transitioning = false};
    }
    if (!schedule.usable()) {
      return {};
    }

    // The fade is centred on the boundary: the named time is its middle.
    const Phase phase = evaluate(schedule, local);
    const int current = phase.night ? night : day;
    const int other = phase.night ? day : night;
    const auto fade = static_cast<double>(kRampMs);
    const double half = fade / 2.0;
    const auto since = static_cast<double>(phase.since_boundary_ms);
    const auto until = static_cast<double>(phase.until_boundary_ms);

    int from = current;
    int to = current;
    double progress = 0.0;
    bool transitioning = false;
    if (since < half) {
      // The second half of the fade into the current phase: 0.5 to 1.
      from = other;
      to = current;
      progress = 0.5 + since / fade;
      transitioning = true;
    } else if (until < half) {
      // The first half of the fade out of it: 0 to 0.5.
      from = current;
      to = other;
      progress = 0.5 - until / fade;
      transitioning = true;
    }
    const int kelvin =
        static_cast<int>(std::lround(std::lerp(static_cast<double>(from), static_cast<double>(to), progress)));
    return Target{.kelvin = kelvin, .transitioning = transitioning};
  }

  std::int64_t tick_interval_ms(Temperatures temperatures) {
    const int swing = std::max(1, temperatures.day - temperatures.night);
    const int uploads = std::max(1, swing / kTargetStepKelvin);
    const std::int64_t tick = kRampMs / uploads;
    return std::clamp(tick, kMinTickMs, kRampMs / 4);
  }

  Rgb kelvin_to_rgb(int kelvin) {
    const double temp = std::clamp(kelvin, 1000, 10000) / 100.0;
    Rgb mul;
    if (temp <= 66.0) {
      mul.r = 1.0;
      mul.g = std::clamp((99.4708025861 * std::log(temp) - 161.1195681661) / 255.0, 0.0, 1.0);
      if (temp <= 19.0) {
        mul.b = 0.0;
      } else {
        mul.b = std::clamp((138.5177312231 * std::log(temp - 10.0) - 305.0447927307) / 255.0, 0.0, 1.0);
      }
    } else {
      mul.r = std::clamp(329.698727446 * std::pow(temp - 60.0, -0.1332047592) / 255.0, 0.0, 1.0);
      mul.g = std::clamp(288.1221695283 * std::pow(temp - 60.0, -0.0755148492) / 255.0, 0.0, 1.0);
      mul.b = 1.0;
    }
    return mul;
  }

  void fill_ramp(std::uint16_t* ramp, std::uint32_t size, const Rgb& multipliers) {
    if (size < 2) {
      return;
    }
    const double scale = 65535.0 / static_cast<double>(size - 1);
    for (std::uint32_t i = 0; i < size; ++i) {
      const double base = i * scale;
      ramp[i] = static_cast<std::uint16_t>(std::clamp(multipliers.r * base, 0.0, 65535.0));
      ramp[size + i] = static_cast<std::uint16_t>(std::clamp(multipliers.g * base, 0.0, 65535.0));
      ramp[2 * size + i] = static_cast<std::uint16_t>(std::clamp(multipliers.b * base, 0.0, 65535.0));
    }
  }

} // namespace shelly::night_light
