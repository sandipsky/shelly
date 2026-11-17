#include "core/weather.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <glib.h>
#include <nlohmann/json.hpp>

namespace shelly::weather {

  namespace {

    using Json = nlohmann::json;

    constexpr const char* kDegree = "\xC2\xB0"; // U+00B0

    std::string format_coordinate(double value) { return std::format("{:.4f}", value); }

    // A bool, or an integer where non-zero is true; anything else is the fallback.
    bool read_bool(const Json& value, bool fallback) {
      if (value.is_boolean()) {
        return value.get<bool>();
      }
      if (value.is_number_integer()) {
        return value.get<std::int64_t>() != 0;
      }
      return fallback;
    }

    std::optional<double> read_number(const Json& object, const char* key) {
      const auto found = object.find(key);
      if (found == object.end() || !found->is_number()) {
        return std::nullopt;
      }
      return found->get<double>();
    }

    std::string read_string(const Json& object, const char* key) {
      const auto found = object.find(key);
      return found != object.end() && found->is_string() ? found->get<std::string>() : std::string{};
    }

  } // namespace

  std::string forecast_url(double latitude, double longitude) {
    return std::format(
        "https://api.open-meteo.com/v1/forecast?latitude={}&longitude={}"
        "&current=temperature_2m,apparent_temperature,wind_speed_10m,wind_direction_10m,weather_code,is_day,"
        "uv_index,relative_humidity_2m"
        "&daily=temperature_2m_max,temperature_2m_min,weather_code,sunrise,sunset"
        "&forecast_days=2&timezone=auto",
        format_coordinate(latitude), format_coordinate(longitude)
    );
  }

  std::optional<Forecast> parse_forecast(std::string_view json, std::string* error) {
    const auto fail = [error](std::string message) -> std::optional<Forecast> {
      if (error != nullptr) {
        *error = std::move(message);
      }
      return std::nullopt;
    };
    const Json root = Json::parse(json, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
      return fail("the response is not JSON");
    }
    Forecast forecast;
    const auto current = root.find("current");
    if (current == root.end() || !current->is_object()) {
      return fail("the response has no current conditions");
    }
    const std::optional<double> temperature = read_number(*current, "temperature_2m");
    const auto code = current->find("weather_code");
    if (!temperature || code == current->end() || !code->is_number_integer()) {
      return fail("the current conditions lack a temperature or weather code");
    }
    forecast.current.temperature_c = *temperature;
    forecast.current.code = code->get<int>();
    forecast.current.day = current->contains("is_day") ? read_bool(current->at("is_day"), true) : true;
    forecast.current.apparent_c = read_number(*current, "apparent_temperature");
    forecast.current.wind_kmh = read_number(*current, "wind_speed_10m").value_or(0.0);
    forecast.current.wind_degrees = static_cast<int>(read_number(*current, "wind_direction_10m").value_or(0.0));
    forecast.current.uv_index = read_number(*current, "uv_index");
    forecast.current.humidity = static_cast<int>(read_number(*current, "relative_humidity_2m").value_or(0.0));

    const auto daily = root.find("daily");
    if (daily == root.end() || !daily->is_object()) {
      return fail("the response has no daily forecast");
    }
    const char* keys[] = {"time", "temperature_2m_max", "temperature_2m_min", "weather_code", "sunrise", "sunset"};
    std::size_t count = SIZE_MAX;
    for (const char* key : keys) {
      const auto array = daily->find(key);
      if (array == daily->end() || !array->is_array()) {
        return fail(std::format("the daily forecast lacks {}", key));
      }
      count = std::min(count, array->size());
    }
    for (std::size_t i = 0; i < count; ++i) {
      const Json& date = daily->at("time")[i];
      const Json& max = daily->at("temperature_2m_max")[i];
      const Json& min = daily->at("temperature_2m_min")[i];
      const Json& day_code = daily->at("weather_code")[i];
      if (!date.is_string() || !max.is_number() || !min.is_number() || !day_code.is_number()) {
        continue; // A broken entry is skipped, as in the reference.
      }
      Day day;
      day.date = date.get<std::string>();
      day.max_c = max.get<double>();
      day.min_c = min.get<double>();
      day.code = static_cast<int>(day_code.get<double>());
      const Json& sunrise = daily->at("sunrise")[i];
      const Json& sunset = daily->at("sunset")[i];
      day.sunrise = sunrise.is_string() ? sunrise.get<std::string>() : std::string{};
      day.sunset = sunset.is_string() ? sunset.get<std::string>() : std::string{};
      forecast.daily.push_back(std::move(day));
    }
    if (const auto offset = root.find("utc_offset_seconds"); offset != root.end() && offset->is_number_integer()) {
      forecast.utc_offset_seconds = offset->get<std::int64_t>();
    }
    return forecast;
  }

  std::optional<Day> today(const Forecast& forecast, std::time_t now) {
    // The place's date: now plus its offset, read as UTC.
    const std::time_t local = now + static_cast<std::time_t>(forecast.utc_offset_seconds);
    std::tm parts{};
    gmtime_r(&local, &parts);
    char date[16] = {};
    std::strftime(date, sizeof(date), "%Y-%m-%d", &parts);
    for (const Day& day : forecast.daily) {
      if (day.date >= date) {
        return day;
      }
    }
    return std::nullopt;
  }

  glyphs::Glyph glyph(int code, bool day) {
    if (code == 0) {
      return day ? glyphs::glyph("sun") : glyphs::glyph("moon");
    }
    if (code == 1 || code == 2) {
      return day ? glyphs::glyph("cloud-sun") : glyphs::glyph("moon-stars");
    }
    if (code == 3) {
      return glyphs::glyph("cloud");
    }
    if (code >= 45 && code <= 48) {
      return glyphs::glyph("cloud-fog");
    }
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) {
      return glyphs::glyph("cloud-rain");
    }
    if ((code >= 71 && code <= 77) || (code >= 85 && code <= 86)) {
      return glyphs::glyph("cloud-snow");
    }
    if (code >= 95 && code <= 99) {
      return glyphs::glyph("cloud-bolt");
    }
    return glyphs::glyph("cloud");
  }

  std::string description(int code) {
    // Verbatim, "Drizzle" for rain included (docs/parity/weather.md, point 4).
    if (code == 0) {
      return "Clear";
    }
    if (code == 1) {
      return "Mostly clear";
    }
    if (code == 2) {
      return "Cloudy";
    }
    if (code == 3) {
      return "Overcast";
    }
    if (code == 45 || code == 48) {
      return "Fog";
    }
    if (code >= 51 && code <= 67) {
      return "Drizzle";
    }
    if (code >= 71 && code <= 77) {
      return "Snow";
    }
    if (code >= 80 && code <= 82) {
      return "Showers";
    }
    if (code == 85 || code == 86) {
      return "Snow showers";
    }
    if (code >= 95 && code <= 99) {
      return "Storm";
    }
    return "Weather";
  }

  Unit unit_from_config(std::string_view value) { return value == "fahrenheit" ? Unit::Fahrenheit : Unit::Celsius; }

  long rounded(double celsius, Unit unit) {
    const double value = unit == Unit::Fahrenheit ? 32.0 + celsius * 1.8 : celsius;
    const long result = std::lround(value);
    return result == 0 ? 0 : result; // No "-0".
  }

  std::string temperature(double celsius, Unit unit, bool vertical) {
    if (vertical) {
      return std::format("{}{}", rounded(celsius, unit), kDegree);
    }
    return std::format("{}{}{}", rounded(celsius, unit), kDegree, unit == Unit::Fahrenheit ? "F" : "C");
  }

  std::string widest_temperature(Unit unit, bool vertical) {
    // Covers -99 to 999 (docs/parity/weather.md, point 15).
    if (vertical) {
      return std::format("-88{}", kDegree);
    }
    return std::format("-88{}{}", kDegree, unit == Unit::Fahrenheit ? "F" : "C");
  }

  std::string compass(int degrees) {
    static constexpr const char* kPoints[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    const double normal = std::fmod(std::fmod(static_cast<double>(degrees), 360.0) + 360.0, 360.0);
    return kPoints[static_cast<std::size_t>(std::lround(normal / 45.0)) % 8];
  }

  std::string wind(double kmh, int degrees, Unit unit) {
    if (unit == Unit::Fahrenheit) {
      return std::format("{} mph {}", std::lround(kmh * 0.621371), compass(degrees));
    }
    return std::format("{} km/h {}", std::lround(kmh), compass(degrees));
  }

  std::string clock_time(std::string_view iso) {
    const std::size_t t = iso.find('T');
    if (t == std::string_view::npos || iso.size() < t + 6 || iso[t + 3] != ':') {
      return std::string{iso};
    }
    return std::string{iso.substr(t + 1, 5)};
  }

  bool polar(const Day& day) {
    const std::string rise = clock_time(day.sunrise);
    const std::string set = clock_time(day.sunset);
    return day.sunrise.empty() || day.sunset.empty() || (rise == "00:00" && set == "00:00");
  }

  std::vector<std::pair<std::string, std::string>> tooltip_rows(const Forecast& forecast, Unit unit, std::time_t now) {
    std::vector<std::pair<std::string, std::string>> rows;
    const Current& current = forecast.current;
    rows.emplace_back("Condition", description(current.code));
    rows.emplace_back("Temperature", temperature(current.temperature_c, unit));
    if (current.apparent_c) {
      rows.emplace_back("Feels like", temperature(*current.apparent_c, unit));
    }
    const std::optional<Day> day = today(forecast, now);
    if (day) {
      rows.emplace_back("Low", temperature(day->min_c, unit));
      rows.emplace_back("High", temperature(day->max_c, unit));
    }
    rows.emplace_back("Humidity", std::format("{} %", current.humidity));
    rows.emplace_back("Wind", wind(current.wind_kmh, current.wind_degrees, unit));
    if (current.uv_index) {
      rows.emplace_back("UV index", std::format("{:.1f}", *current.uv_index));
    }
    if (day && !polar(*day)) {
      rows.emplace_back("Sunrise", clock_time(day->sunrise));
      rows.emplace_back("Sunset", clock_time(day->sunset));
    }
    return rows;
  }

  std::string geocoding_url(std::string_view query) {
    const std::string text{query};
    gchar* escaped = g_uri_escape_string(text.c_str(), nullptr, FALSE);
    std::string url =
        std::format("https://geocoding-api.open-meteo.com/v1/search?name={}&count=10&language=en&format=json", escaped);
    g_free(escaped);
    return url;
  }

  std::string place_label(std::string_view name, std::string_view admin1, std::string_view country) {
    std::string label{name};
    const auto add = [&label](std::string_view part) {
      if (part.empty()) {
        return;
      }
      if (!label.empty()) {
        label += ", ";
      }
      label += part;
    };
    if (!(admin1.find(name) != std::string_view::npos && !name.empty())) {
      add(admin1);
    }
    add(country);
    return label;
  }

  std::optional<std::vector<Place>> parse_places(std::string_view json, std::string* error) {
    const Json root = Json::parse(json, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
      if (error != nullptr) {
        *error = "the response is not JSON";
      }
      return std::nullopt;
    }
    if (root.value("error", false)) {
      if (error != nullptr) {
        *error = read_string(root, "reason");
      }
      return std::nullopt;
    }
    std::vector<Place> places;
    const auto results = root.find("results"); // Absent when nothing matched.
    if (results == root.end() || !results->is_array()) {
      return places;
    }
    for (const Json& result : *results) {
      if (!result.is_object()) {
        continue;
      }
      const std::optional<double> latitude = read_number(result, "latitude");
      const std::optional<double> longitude = read_number(result, "longitude");
      const std::string name = read_string(result, "name");
      if (!latitude || !longitude || name.empty()) {
        continue;
      }
      const std::string admin1 = read_string(result, "admin1");
      const std::string country = read_string(result, "country");
      Place place;
      place.name = name;
      place.detail = admin1.empty() ? country : (country.empty() ? admin1 : admin1 + ", " + country);
      place.label = place_label(name, admin1, country);
      place.latitude = *latitude;
      place.longitude = *longitude;
      places.push_back(std::move(place));
    }
    return places;
  }

} // namespace shelly::weather
