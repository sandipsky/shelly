#include "ui/widgets/weather/weather_widget.hpp"

#include <ctime>
#include <format>
#include <glib.h>

namespace shelly::ui::bar {

  namespace {

    // "Updated 14:05" today, "Updated 16 Nov 14:05" before (docs/parity/weather.md, point 2),
    // in the system's zone.
    std::string updated(std::time_t when) {
      std::tm then{};
      std::tm now{};
      const std::time_t current = std::time(nullptr);
      localtime_r(&when, &then);
      localtime_r(&current, &now);
      char text[32] = {};
      const bool same_day = then.tm_year == now.tm_year && then.tm_yday == now.tm_yday;
      std::strftime(text, sizeof(text), same_day ? "%H:%M" : "%d %b %H:%M", &then);
      return std::format("Updated {}", text);
    }

    std::string place_of(const services::WeatherService::Location& location) {
      if (!location.name.empty()) {
        return location.name;
      }
      return std::format("{:.4f}, {:.4f}", location.latitude, location.longitude);
    }

  } // namespace

  WeatherWidget::WeatherWidget(const Context& context)
      : BarWidget(context, "weather"), weather_(context.services.weather),
        icon_(glyphs::glyph("cloud"), IconSize::Inherit) {
    add_css_class("shelly-weather");
    icon_.set_halign(Gtk::Align::CENTER);
    append(icon_);
    temperature_.add_css_class("shelly-bar-text");
    temperature_.set_xalign(on_vertical_bar() ? 0.5F : 1.0F);
    append(temperature_);

    watch("widget.weather.visible", [this] { sync_watch(); });
    watch("widget.weather.unit", [this] { refresh(); });
    keep(weather_.signal_changed().connect([this] { refresh(); }));
    sync_watch();
    refresh();
  }

  // NFR-02: nothing is fetched for a hidden widget.
  void WeatherWidget::sync_watch() {
    if (settings().get_bool("widget.weather.visible")) {
      if (!watch_) {
        watch_ = weather_.watch();
      }
    } else {
      watch_.reset();
    }
    refresh();
  }

  void WeatherWidget::refresh() {
    // WGT-03, WX-05: no place, no widget.
    const std::optional<services::WeatherService::Location>& location = weather_.location();
    set_available(location.has_value());
    if (!location) {
      return;
    }
    const weather::Unit unit = weather::unit_from_config(settings().get_string("widget.weather.unit"));
    const bool vertical = on_vertical_bar();

    // DS-04: room for the widest value, whatever shows now.
    const std::string widest = weather::widest_temperature(unit, vertical);
    temperature_.set_width_chars(static_cast<int>(g_utf8_strlen(widest.c_str(), -1)));

    std::string tooltip = place_of(*location);
    const std::optional<weather::Forecast>& forecast = weather_.forecast();
    if (forecast) {
      icon_.set_glyph(weather::glyph(forecast->current.code, forecast->current.day));
      temperature_.set_text(weather::temperature(forecast->current.temperature_c, unit, vertical));
      temperature_.set_visible(true);
      for (const auto& [key, value] : weather::tooltip_rows(*forecast, unit, std::time(nullptr))) {
        tooltip += std::format("\n{}: {}", key, value);
      }
      if (weather_.stale() && weather_.fetched_at()) {
        tooltip += "\n" + updated(*weather_.fetched_at());
      }
    } else {
      // Before the first data: the glyph alone (docs/parity/weather.md, point 1).
      icon_.set_glyph(glyphs::glyph("cloud"));
      temperature_.set_text("");
      temperature_.set_visible(false);
      tooltip += "\n" + (weather_.error().empty() ? std::string{"Fetching weather…"} : weather_.error());
    }
    set_widget_tooltip(tooltip);
  }

} // namespace shelly::ui::bar
