// NL-03 to NL-11 (TEST-01): night-light schedule maths, the fade, the temperature rules and
// the gamma ramp (docs/parity/nightlight.md); the night-light OSD (OSD-02).
#include "core/night_light.hpp"
#include "core/osd.hpp"

#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>

namespace nl = shelly::night_light;
using Catch::Approx;

namespace {

  nl::LocalTime at(int hour, int minute, int second = 0, int day_of_year = 171, std::int64_t utc_offset_s = 7200) {
    return nl::LocalTime{
        .day_of_year = day_of_year, .minute = hour * 60 + minute, .second = second, .utc_offset_s = utc_offset_s
    };
  }

  nl::Schedule custom(int night_starts, int day_starts) {
    nl::Schedule schedule;
    schedule.custom = true;
    schedule.night_starts = night_starts;
    schedule.day_starts = day_starts;
    return schedule;
  }

  nl::Schedule place(double latitude, double longitude) {
    nl::Schedule schedule;
    schedule.latitude = latitude;
    schedule.longitude = longitude;
    return schedule;
  }

  constexpr std::int64_t kMinuteMs = 60 * 1000;

} // namespace

TEST_CASE("Day leads night by at least 100 K, as the reference adjusts it", "[nightlight]") {
  CHECK(nl::effective_temperatures(6500, 4000) == nl::Temperatures{6500, 4000});
  CHECK(nl::effective_temperatures(5000, 5000) == nl::Temperatures{5000, 4900});
  CHECK(nl::effective_temperatures(4000, 6500) == nl::Temperatures{4000, 3900});
  CHECK(nl::effective_temperatures(1000, 1000) == nl::Temperatures{1100, 1000});
  CHECK(nl::effective_temperatures(20000, 500) == nl::Temperatures{10000, 1000});
}

TEST_CASE("Dragging one temperature past the other pushes the other along", "[nightlight]") {
  const nl::Temperatures both{6500, 4000};
  CHECK(nl::linked_temperatures(both, true, 7000) == nl::Temperatures{7000, 4000});
  CHECK(nl::linked_temperatures(both, true, 4000) == nl::Temperatures{4000, 3900});
  CHECK(nl::linked_temperatures(both, true, 1000) == nl::Temperatures{1100, 1000});
  CHECK(nl::linked_temperatures(both, false, 3000) == nl::Temperatures{6500, 3000});
  CHECK(nl::linked_temperatures(both, false, 6500) == nl::Temperatures{6600, 6500});
  CHECK(nl::linked_temperatures(both, false, 10000) == nl::Temperatures{10000, 9900});
}

TEST_CASE("Clock times are HH:MM", "[nightlight]") {
  CHECK(nl::clock_minutes("07:30") == 450);
  CHECK(nl::clock_minutes("00:00") == 0);
  CHECK(nl::clock_minutes("23:59") == 1439);
  CHECK_FALSE(nl::clock_minutes("24:00").has_value());
  CHECK_FALSE(nl::clock_minutes("7:30").has_value());
  CHECK_FALSE(nl::clock_minutes("07:60").has_value());
  CHECK_FALSE(nl::clock_minutes("").has_value());
}

TEST_CASE("Sunrise and sunset come from the coordinates, locally", "[nightlight]") {
  const auto near = [](int actual, int expected) { return std::abs(actual - expected) <= 3; };

  // NL-11, against published times: Berlin at midsummer (CEST) and midwinter (CET).
  const nl::SolarTimes summer = nl::solar_times(52.52, 13.405, at(12, 0, 0, 171, 7200));
  CHECK(near(summer.sunrise, 4 * 60 + 43));
  CHECK(near(summer.sunset, 21 * 60 + 33));
  const nl::SolarTimes winter = nl::solar_times(52.52, 13.405, at(12, 0, 0, 354, 3600));
  CHECK(near(winter.sunrise, 8 * 60 + 15));
  CHECK(near(winter.sunset, 15 * 60 + 54));
  // The southern hemisphere: Sydney in December (AEDT).
  const nl::SolarTimes sydney = nl::solar_times(-33.87, 151.21, at(12, 0, 0, 354, 39600));
  CHECK(near(sydney.sunrise, 5 * 60 + 41));
  CHECK(near(sydney.sunset, 20 * 60 + 5));

  // Polar night and polar day in Tromsø.
  CHECK(nl::solar_times(69.65, 18.96, at(12, 0, 0, 354, 3600)).polar_night());
  CHECK(nl::solar_times(69.65, 18.96, at(12, 0, 0, 171, 7200)).polar_day());
}

TEST_CASE("The phase follows custom times, either way round midnight", "[nightlight]") {
  // NL-06: night 22:00 to 06:00.
  const nl::Schedule overnight = custom(22 * 60, 6 * 60);
  nl::Phase phase = nl::evaluate(overnight, at(23, 0));
  CHECK(phase.night);
  CHECK(phase.since_boundary_ms == 60 * kMinuteMs);
  CHECK(phase.until_boundary_ms == 7 * 60 * kMinuteMs);
  phase = nl::evaluate(overnight, at(12, 0, 30));
  CHECK_FALSE(phase.night);
  CHECK(phase.since_boundary_ms == 6 * 60 * kMinuteMs + 30000);
  CHECK(phase.until_boundary_ms == 10 * 60 * kMinuteMs - 30000);

  // Night inside one day: 01:00 to 05:00.
  const nl::Schedule early = custom(60, 300);
  CHECK(nl::evaluate(early, at(3, 0)).night);
  CHECK_FALSE(nl::evaluate(early, at(6, 0)).night);
  CHECK_FALSE(nl::evaluate(early, at(0, 30)).night);

  // The sun: Berlin in December, at noon it is day; at 20:00 night.
  const nl::Schedule berlin = place(52.52, 13.405);
  CHECK_FALSE(nl::evaluate(berlin, at(12, 0, 0, 354, 3600)).night);
  CHECK(nl::evaluate(berlin, at(20, 0, 0, 354, 3600)).night);
  // Polar night: night all day, nothing to fade.
  const nl::Phase polar = nl::evaluate(place(69.65, 18.96), at(12, 0, 0, 354, 3600));
  CHECK(polar.night);
  CHECK(polar.since_boundary_ms >= 30 * kMinuteMs);
  CHECK(polar.until_boundary_ms >= 30 * kMinuteMs);
}

TEST_CASE("The temperature fades over an hour centred on each boundary", "[nightlight]") {
  const nl::Schedule plan = custom(20 * 60, 7 * 60);
  const nl::Temperatures temps{6500, 4000};

  // Midday and midnight: steady.
  CHECK(nl::target(plan, false, temps, at(12, 0)) == nl::Target{6500, false});
  CHECK(nl::target(plan, false, temps, at(0, 0)) == nl::Target{4000, false});
  // Half an hour before and after: the edges of the fade.
  CHECK(nl::target(plan, false, temps, at(19, 30)) == nl::Target{6500, false});
  CHECK(nl::target(plan, false, temps, at(20, 30)) == nl::Target{4000, false});
  // The named time is the middle; ten minutes either side are a third of the way.
  CHECK(nl::target(plan, false, temps, at(20, 0)) == nl::Target{5250, true});
  CHECK(nl::target(plan, false, temps, at(20, 10)) == nl::Target{4833, true});
  CHECK(nl::target(plan, false, temps, at(19, 50)) == nl::Target{5667, true});
  // The morning goes the other way.
  CHECK(nl::target(plan, false, temps, at(7, 10)) == nl::Target{5667, true});

  // NL-02: force holds the night temperature, at any time and without a schedule.
  CHECK(nl::target(plan, true, temps, at(12, 0)) == nl::Target{4000, false});
  CHECK(nl::target(nl::Schedule{}, true, temps, at(12, 0)) == nl::Target{4000, false});
  // NL-11: no place and no custom times: nothing applies.
  CHECK_FALSE(nl::target(nl::Schedule{}, false, temps, at(12, 0)).kelvin.has_value());
  CHECK_FALSE(nl::Schedule{}.usable());
}

TEST_CASE("Fade steps are about 50 K, between 2 s and a quarter of the hour apart", "[nightlight]") {
  CHECK(nl::tick_interval_ms({6500, 4000}) == 72000);
  CHECK(nl::tick_interval_ms({10000, 1000}) == 20000);
  CHECK(nl::tick_interval_ms({6500, 6400}) == 15 * kMinuteMs);
}

TEST_CASE("A colour temperature becomes a gamma ramp", "[nightlight]") {
  const nl::Rgb neutral = nl::kelvin_to_rgb(6500);
  CHECK(neutral.r == Approx(1.0));
  CHECK(neutral.g == Approx(0.9965).margin(0.001));
  CHECK(neutral.b == Approx(0.9806).margin(0.001));
  const nl::Rgb candle = nl::kelvin_to_rgb(1000);
  CHECK(candle.r == Approx(1.0));
  CHECK(candle.g == Approx(0.2664).margin(0.001));
  CHECK(candle.b == Approx(0.0));
  // Clamped to the accepted range.
  CHECK(nl::kelvin_to_rgb(500).g == Approx(candle.g));

  std::array<std::uint16_t, 9> ramp{};
  nl::fill_ramp(ramp.data(), 3, nl::Rgb{1.0, 0.5, 0.0});
  CHECK(ramp == std::array<std::uint16_t, 9>{0, 32767, 65535, 0, 16383, 32767, 0, 0, 0});
}

TEST_CASE("The night-light OSD says what the toggle did", "[nightlight][osd]") {
  namespace osd = shelly::osd;
  const osd::Content off = osd::night_light_content(false, true, true);
  CHECK(off.text == "Night Light Off");
  CHECK(off.inactive);
  CHECK(off.glyph == shelly::glyphs::glyph("moon-off"));
  CHECK(osd::night_light_content(true, true, false).text == "Always On");
  CHECK(osd::night_light_content(true, false, true).text == "Running");
  CHECK(osd::night_light_content(true, false, false).text == "Scheduled");
  CHECK(osd::night_light_content(true, false, false).kind == osd::Kind::NightLight);
}
