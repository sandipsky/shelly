#include "settings/night_light_schedule_row.hpp"

#include "core/glyphs.hpp"
#include "core/night_light.hpp"

#include <chrono>
#include <format>
#include <string>

namespace shelly::settings {

  namespace {

    std::string clock_text(int minutes) { return std::format("{:02}:{:02}", minutes / 60, minutes % 60); }

  } // namespace

  NightLightScheduleRow::NightLightScheduleRow(Context& context)
      : ui::Row("Sunrise and sunset"), context_(context),
        button_("Choose location", ui::Button::Variant::Default, glyphs::glyph("map-pin")) {
    add_css_class("shelly-settings-row");
    // WX-01: the place is chosen by searching, on the Weather widget's sub-page.
    button_.signal_clicked().connect([this] { context_.navigate(Location{config::Page::Bar, "Weather"}); });
    set_control(button_);
    for (const char* key : {"location.custom_schedule", "location.latitude", "location.longitude", "location.name"}) {
      connections_.push_back(context_.store.connect(key, [this] { refresh(); }));
    }
    refresh();
  }

  NightLightScheduleRow::~NightLightScheduleRow() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  void NightLightScheduleRow::refresh() {
    const config::Snapshot& snapshot = context_.store.snapshot();
    set_visible(!snapshot.get_bool("location.custom_schedule"));
    if (!snapshot.is_set("location.latitude") || !snapshot.is_set("location.longitude")) {
      set_label("No location");
      set_description(
          "Without a place there is no sunrise or sunset to follow. Choose one for the weather, or use custom times."
      );
      button_.set_visible(true);
      return;
    }
    button_.set_visible(false);
    const std::string& place = snapshot.get_string("location.name");
    set_label(place.empty() ? std::string{"Today"} : std::format("Today in {}", place));
    // As night light computes it: locally, in the system's time zone (NL-11).
    const night_light::SolarTimes times = night_light::solar_times(
        snapshot.get_number("location.latitude"), snapshot.get_number("location.longitude"),
        night_light::local_time(std::chrono::system_clock::now())
    );
    if (times.polar_night()) {
      set_description("The sun does not rise today, so it is night all day.");
    } else if (times.polar_day()) {
      set_description("The sun does not set today, so it is day all day.");
    } else {
      set_description(
          std::format(
              "Sunrise {}, sunset {}. Colours change over the hour around each.", clock_text(times.sunrise),
              clock_text(times.sunset)
          )
      );
    }
  }

} // namespace shelly::settings
