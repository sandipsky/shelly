// TEST-01: weather response parsing and unit conversion (docs/parity/weather.md).

#include "core/weather.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <ctime>
#include <string>

using namespace shelly::weather;
using Catch::Approx;

namespace {

  // Open-Meteo's answer for Berlin on 2026-11-17 (docs/parity/weather.md, Sample responses).
  constexpr const char* kBerlin = R"({
    "latitude": 52.528915, "longitude": 13.423877, "generationtime_ms": 0.311,
    "utc_offset_seconds": 3600, "timezone": "Europe/Berlin", "timezone_abbreviation": "GMT+1", "elevation": 46.0,
    "current": {"time": "2026-11-17T10:15", "interval": 900, "temperature_2m": 5.1, "apparent_temperature": 2.5,
                "wind_speed_10m": 6.5, "wind_direction_10m": 161, "weather_code": 3, "is_day": 1,
                "uv_index": 1.26, "relative_humidity_2m": 85},
    "daily": {"time": ["2026-11-17", "2026-11-18"],
              "temperature_2m_max": [8.7, 10.5], "temperature_2m_min": [4.7, 8.0],
              "weather_code": [80, 80],
              "sunrise": ["2026-11-17T07:31", "2026-11-18T07:33"],
              "sunset": ["2026-11-17T16:10", "2026-11-18T16:09"]}
  })";

  // 2026-11-17 10:00 UTC.
  constexpr std::time_t kMorning = 1794909600;

  std::string with_current(const std::string& current) {
    return R"({"current": )"
        + current
        + R"(, "daily": {"time": [], "temperature_2m_max": [], "temperature_2m_min": [], "weather_code": [],
             "sunrise": [], "sunset": []}})";
  }

} // namespace

TEST_CASE("a forecast is parsed", "[weather]") {
  std::string error;
  const auto forecast = parse_forecast(kBerlin, &error);
  REQUIRE(forecast);
  CHECK(error.empty());
  CHECK(forecast->current.temperature_c == Approx(5.1));
  CHECK(forecast->current.code == 3);
  CHECK(forecast->current.day);
  CHECK(forecast->current.humidity == 85);
  CHECK(forecast->current.wind_kmh == Approx(6.5));
  CHECK(forecast->current.wind_degrees == 161);
  REQUIRE(forecast->current.apparent_c);
  CHECK(*forecast->current.apparent_c == Approx(2.5));
  CHECK(forecast->utc_offset_seconds == 3600);
  REQUIRE(forecast->daily.size() == 2);
  CHECK(forecast->daily[0].min_c == Approx(4.7));
  CHECK(forecast->daily[0].max_c == Approx(8.7));

  const auto day = today(*forecast, kMorning);
  REQUIRE(day);
  CHECK(day->date == "2026-11-17");
  CHECK(clock_time(day->sunrise) == "07:31");
  CHECK(clock_time(day->sunset) == "16:10");
}

TEST_CASE("a broken forecast is a failed fetch", "[weather]") {
  CHECK_FALSE(parse_forecast("not json"));
  CHECK_FALSE(parse_forecast(R"({"daily": {}})"));
  CHECK_FALSE(parse_forecast(R"({"current": {"temperature_2m": 1, "weather_code": 3}})"));    // No daily.
  CHECK_FALSE(parse_forecast(with_current(R"({"weather_code": 3})")));                        // No temperature.
  CHECK_FALSE(parse_forecast(with_current(R"({"temperature_2m": 1, "weather_code": 3.0})"))); // Not an integer.
  std::string error;
  CHECK_FALSE(
      parse_forecast(R"({"current": {"temperature_2m": 1, "weather_code": 3}, "daily": {"time": []}})", &error)
  );
  CHECK_FALSE(error.empty());
}

TEST_CASE("is_day accepts integers and booleans only", "[weather]") {
  const auto day_of = [](const std::string& value) {
    return parse_forecast(with_current(R"({"temperature_2m": 1, "weather_code": 0, "is_day": )" + value + "}"))
        ->current.day;
  };
  CHECK(day_of("1"));
  CHECK_FALSE(day_of("0"));
  CHECK(day_of("true"));
  CHECK_FALSE(day_of("false"));
  CHECK(day_of(R"("0")")); // A string is not accepted: the fallback, day.
  CHECK(parse_forecast(with_current(R"({"temperature_2m": 1, "weather_code": 0})"))->current.day);
}

TEST_CASE("missing optional values", "[weather]") {
  const auto forecast = parse_forecast(
      with_current(R"({"temperature_2m": 1, "weather_code": 0, "apparent_temperature": null, "uv_index": null})")
  );
  REQUIRE(forecast);
  CHECK_FALSE(forecast->current.apparent_c);
  CHECK_FALSE(forecast->current.uv_index);
  const auto rows = tooltip_rows(*forecast, Unit::Celsius, kMorning);
  for (const auto& [key, value] : rows) {
    CHECK(key != "Feels like");
    CHECK(key != "UV index");
    CHECK(key != "Low"); // No daily entry for today.
  }
}

TEST_CASE("today follows the place's own date", "[weather]") {
  Forecast forecast;
  forecast.daily = {Day{"2026-11-16", 1, 0, 0, "", ""}, Day{"2026-11-17", 2, 1, 0, "", ""}};
  // 23:30 UTC on the 16th is already the 17th in Kiritimati (+14 h), still the 16th in Honolulu.
  constexpr std::time_t kLate = 1794871800;
  forecast.utc_offset_seconds = 50400;
  CHECK(today(forecast, kLate)->date == "2026-11-17");
  forecast.utc_offset_seconds = -36000;
  CHECK(today(forecast, kLate)->date == "2026-11-16");
  forecast.daily.resize(1);
  forecast.utc_offset_seconds = 50400;
  CHECK_FALSE(today(forecast, kLate)); // Yesterday's entry only: dropped.
}

TEST_CASE("temperatures convert before they round", "[weather]") {
  CHECK(rounded(0.0, Unit::Fahrenheit) == 32);
  CHECK(rounded(100.0, Unit::Fahrenheit) == 212);
  CHECK(rounded(-40.0, Unit::Fahrenheit) == -40);
  CHECK(rounded(37.0, Unit::Fahrenheit) == 99);
  CHECK(
      temperature(0.4, Unit::Celsius)
      == "0\xC2\xB0"
         "C"
  );
  CHECK(
      temperature(0.4, Unit::Fahrenheit)
      == "33\xC2\xB0"
         "F"
  );
  CHECK(
      temperature(-17.8, Unit::Fahrenheit)
      == "0\xC2\xB0"
         "F"
  ); // -0.04, never "-0".
  CHECK(rounded(2.5, Unit::Celsius) == 3);
  CHECK(rounded(-2.5, Unit::Celsius) == -3);
  CHECK(
      temperature(-0.4, Unit::Celsius)
      == "0\xC2\xB0"
         "C"
  );
  CHECK(temperature(5.1, Unit::Celsius, true) == "5\xC2\xB0");
  CHECK(unit_from_config("fahrenheit") == Unit::Fahrenheit);
  CHECK(unit_from_config("celsius") == Unit::Celsius);
}

TEST_CASE("wind speed and direction", "[weather]") {
  CHECK(wind(6.5, 161, Unit::Celsius) == "7 km/h S");
  CHECK(wind(6.5, 161, Unit::Fahrenheit) == "4 mph S");
  CHECK(compass(0) == "N");
  CHECK(compass(22) == "N");
  CHECK(compass(23) == "NE");
  CHECK(compass(337) == "NW");
  CHECK(compass(359) == "N");
  CHECK(compass(-45) == "NW");
  CHECK(compass(720) == "N");
}

TEST_CASE("weather codes give the reference's glyphs and words", "[weather]") {
  CHECK(glyph(0, true) == shelly::glyphs::glyph("sun"));
  CHECK(glyph(0, false) == shelly::glyphs::glyph("moon"));
  CHECK(glyph(2, false) == shelly::glyphs::glyph("moon-stars"));
  CHECK(glyph(3, false) == shelly::glyphs::glyph("cloud"));
  CHECK(glyph(48, true) == shelly::glyphs::glyph("cloud-fog"));
  CHECK(glyph(63, true) == shelly::glyphs::glyph("cloud-rain"));
  CHECK(glyph(82, true) == shelly::glyphs::glyph("cloud-rain"));
  CHECK(glyph(86, true) == shelly::glyphs::glyph("cloud-snow"));
  CHECK(glyph(99, true) == shelly::glyphs::glyph("cloud-bolt"));
  CHECK(glyph(4, true) == shelly::glyphs::glyph("cloud"));
  CHECK(description(2) == "Cloudy");
  CHECK(description(63) == "Drizzle"); // Verbatim from the reference.
  CHECK(description(81) == "Showers");
  CHECK(description(100) == "Weather");
}

TEST_CASE("the tooltip rows of the Berlin sample", "[weather]") {
  const auto rows = tooltip_rows(*parse_forecast(kBerlin), Unit::Celsius, kMorning);
  const auto value = [&rows](const std::string& key) {
    for (const auto& [k, v] : rows) {
      if (k == key) {
        return v;
      }
    }
    return std::string{"(absent)"};
  };
  CHECK(value("Condition") == "Overcast");
  CHECK(
      value("Temperature")
      == "5\xC2\xB0"
         "C"
  );
  CHECK(
      value("Feels like")
      == "3\xC2\xB0"
         "C"
  );
  CHECK(
      value("Low")
      == "5\xC2\xB0"
         "C"
  );
  CHECK(
      value("High")
      == "9\xC2\xB0"
         "C"
  );
  CHECK(value("Humidity") == "85 %");
  CHECK(value("Wind") == "7 km/h S");
  CHECK(value("UV index") == "1.3");
  CHECK(value("Sunrise") == "07:31");
  CHECK(value("Sunset") == "16:10");
}

TEST_CASE("polar days leave out sunrise and sunset", "[weather]") {
  CHECK(polar(Day{"2026-11-17", 0, 0, 0, "2026-11-17T00:00", "2026-11-17T00:00"}));
  CHECK_FALSE(polar(Day{"2026-11-17", 0, 0, 0, "2026-11-17T07:31", "2026-11-17T16:10"}));
}

TEST_CASE("the forecast request", "[weather]") {
  const std::string url = forecast_url(52.52437, 13.41053);
  CHECK(url.starts_with("https://api.open-meteo.com/v1/forecast?latitude=52.5244&longitude=13.4105&"));
  CHECK(url.find("forecast_days=2") != std::string::npos);
  CHECK(url.find("hourly") == std::string::npos);
  CHECK(forecast_url(-79.39864, 1.0).find("latitude=-79.3986") != std::string::npos);
  CHECK(url.find("noctalia") == std::string::npos); // REF-20.
}

TEST_CASE("the place search", "[weather]") {
  CHECK(
      geocoding_url("S\xC3\xA3o Paulo")
      == "https://geocoding-api.open-meteo.com/v1/search?name=S%C3%A3o%20Paulo&count=10&language=en&format=json"
  );
  CHECK(geocoding_url("Toronto, ON").find("name=Toronto%2C%20ON&") != std::string::npos);
  CHECK(geocoding_url("a&b").find("name=a%26b&") != std::string::npos);

  const auto places = parse_places(R"({"results":[
      {"id":2950159,"name":"Berlin","latitude":52.52437,"longitude":13.41053,"country":"Germany",
       "admin1":"State of Berlin"},
      {"id":5083330,"name":"Berlin","latitude":44.46867,"longitude":-71.18508,"country":"United States",
       "admin1":"New Hampshire"},
      {"id":1,"name":"Nowhere","longitude":1.0},
      {"id":2,"name":"Lonely","latitude":1.0,"longitude":2.0}],
     "generationtime_ms":0.209})");
  REQUIRE(places);
  REQUIRE(places->size() == 3); // The one without a latitude is skipped.
  CHECK((*places)[0].label == "Berlin, Germany");
  CHECK((*places)[0].latitude == Approx(52.52437));
  CHECK((*places)[1].label == "Berlin, New Hampshire, United States");
  CHECK((*places)[1].detail == "New Hampshire, United States");
  CHECK((*places)[2].label == "Lonely");

  const auto none = parse_places(R"({"generationtime_ms":0.10})");
  REQUIRE(none);
  CHECK(none->empty());
  std::string error;
  CHECK_FALSE(parse_places(R"({"reason":"Parameter count must be between 1 and 100.","error":true})", &error));
  CHECK(error == "Parameter count must be between 1 and 100.");
}
