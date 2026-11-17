#pragma once

#include "core/glyphs.hpp"

#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The pure part of the Weather widget and the location search (WX-01 to WX-05;
// docs/parity/weather.md): Open-Meteo's requests and responses, weather codes, units and
// texts. Unit-tested from text (TEST-01): no network here.
//
// The code table, conversions and parsing rules are ported from the reference's
// src/system/weather_service.cpp and src/shell/bar/widgets/weather_widget.cpp.
// Copyright (c) 2026 noctalia-dev, MIT licence (THIRD_PARTY_NOTICES.md).
namespace shelly::weather {

  struct Current {
    double temperature_c = 0.0;
    std::optional<double> apparent_c;
    double wind_kmh = 0.0;
    int wind_degrees = 0;
    int code = 0;
    bool day = true;
    std::optional<double> uv_index;
    int humidity = 0;
  };

  struct Day {
    std::string date; // "2026-11-17", the place's local date.
    double max_c = 0.0;
    double min_c = 0.0;
    int code = 0;
    std::string sunrise; // "2026-11-17T07:31", the place's local time; may be empty.
    std::string sunset;
  };

  struct Forecast {
    Current current;
    std::vector<Day> daily;
    std::int64_t utc_offset_seconds = 0;
  };

  // The forecast request for a place (Open-Meteo, as the reference asks it, without the
  // hourly data and with two days: docs/parity/weather.md, point 6).
  [[nodiscard]] std::string forecast_url(double latitude, double longitude);

  // Parses a forecast response. Nothing, with `error` set, when a required field is
  // missing or has the wrong type: the fetch then counts as failed.
  [[nodiscard]] std::optional<Forecast> parse_forecast(std::string_view json, std::string* error = nullptr);

  // Today's entry, by the place's own date at `now`. Nothing when the data is too old.
  [[nodiscard]] std::optional<Day> today(const Forecast& forecast, std::time_t now);

  // The reference's glyphs (WX-03): day and night differ for codes 0 to 2.
  [[nodiscard]] glyphs::Glyph glyph(int code, bool day);
  // The reference's short description, as its tooltip shows it.
  [[nodiscard]] std::string description(int code);

  enum class Unit { Celsius, Fahrenheit };
  [[nodiscard]] Unit unit_from_config(std::string_view value);

  // Converted first, then rounded half away from zero; never "-0".
  [[nodiscard]] long rounded(double celsius, Unit unit);
  // "5°C", "41°F"; on a vertical bar "5°".
  [[nodiscard]] std::string temperature(double celsius, Unit unit, bool vertical = false);
  // The widest temperature the bar reserves room for (DS-04).
  [[nodiscard]] std::string widest_temperature(Unit unit, bool vertical);

  // "7 km/h S"; Fahrenheit goes with mph, as the reference's imperial system.
  [[nodiscard]] std::string wind(double kmh, int degrees, Unit unit);
  [[nodiscard]] std::string compass(int degrees);

  // "07:31" out of "2026-11-17T07:31"; the text as it is when it does not parse.
  [[nodiscard]] std::string clock_time(std::string_view iso);
  // Polar night or day: sunrise and sunset carry no information then.
  [[nodiscard]] bool polar(const Day& day);

  // The widget's tooltip lines: the place, then key and value pairs (§6.3, WX-05).
  [[nodiscard]] std::vector<std::pair<std::string, std::string>>
  tooltip_rows(const Forecast& forecast, Unit unit, std::time_t now);

  // A place found by the location search (WX-01).
  struct Place {
    std::string name;   // "Berlin"
    std::string detail; // "State of Berlin, Germany"
    std::string label;  // What is stored and shown: "Berlin, Germany".
    double latitude = 0.0;
    double longitude = 0.0;
  };

  // Open-Meteo's geocoding search (REF-20: never the reference's own endpoint).
  [[nodiscard]] std::string geocoding_url(std::string_view query);
  // The places in a geocoding response; an empty list when there are none. Nothing,
  // with `error` set, for a response that is not one.
  [[nodiscard]] std::optional<std::vector<Place>> parse_places(std::string_view json, std::string* error = nullptr);
  // "name, admin1, country" without empty parts, and without an admin1 that already
  // contains the name (docs/parity/weather.md, point 12).
  [[nodiscard]] std::string place_label(std::string_view name, std::string_view admin1, std::string_view country);

} // namespace shelly::weather
