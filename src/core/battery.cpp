#include "core/battery.hpp"

#include <algorithm>
#include <cmath>
#include <format>

namespace shelly::battery {

  State state_from_upower(std::int64_t value) {
    if (value >= 0 && value <= 6) {
      return static_cast<State>(value);
    }
    return State::Unknown;
  }

  int rounded(double percentage) { return static_cast<int>(std::lround(std::clamp(percentage, 0.0, 100.0))); }

  glyphs::Glyph glyph(const std::optional<Battery>& battery) {
    if (!battery) {
      return glyphs::glyph("plug");
    }
    switch (battery->state) {
    case State::Charging:
      return glyphs::glyph("battery-charging");
    case State::FullyCharged:
    case State::PendingCharge:
      return glyphs::glyph("battery-charging-2"); // The reference's "battery-plugged".
    case State::Unknown:
      if (battery->percentage <= 0.0) {
        return glyphs::glyph("battery-exclamation");
      }
      break;
    default:
      break;
    }
    // The raw percentage, not the rounded one, as the reference compares it.
    const double level = battery->percentage;
    if (level >= 85.0) {
      return glyphs::glyph("battery-4");
    }
    if (level >= 55.0) {
      return glyphs::glyph("battery-3");
    }
    if (level >= 30.0) {
      return glyphs::glyph("battery-2");
    }
    if (level >= 10.0) {
      return glyphs::glyph("battery-1");
    }
    return glyphs::glyph("battery"); // The reference's "battery-0".
  }

  bool is_low(const Battery& battery) {
    const bool plugged = battery.state == State::Charging
        || battery.state == State::FullyCharged
        || battery.state == State::PendingCharge;
    return !plugged && rounded(battery.percentage) <= kLowPercent;
  }

  std::string format_duration(std::int64_t seconds) {
    if (seconds < 60) {
      return "<1 min";
    }
    const std::int64_t minutes = seconds / 60;
    const std::int64_t hours = minutes / 60;
    const std::int64_t rest = minutes % 60;
    if (hours == 0) {
      return std::format("{} min", rest);
    }
    if (rest == 0) {
      return std::format("{} h", hours);
    }
    return std::format("{} h {} min", hours, rest);
  }

  std::string state_text(const Battery& battery) {
    switch (battery.state) {
    case State::Charging:
      return battery.seconds_to_full > 0
          ? std::format("Charging, {} until full", format_duration(battery.seconds_to_full))
          : std::string{"Charging"};
    case State::Discharging:
      return battery.seconds_to_empty > 0 ? std::format("{} remaining", format_duration(battery.seconds_to_empty))
                                          : std::string{"Discharging"};
    case State::FullyCharged:
      return "Fully charged";
    case State::PendingCharge:
      return "Plugged in";
    case State::PendingDischarge:
      return "Pending discharge";
    case State::Empty:
      return "Empty";
    case State::Unknown:
      return {};
    }
    return {};
  }

  std::string tooltip(const std::optional<Battery>& battery) {
    if (!battery) {
      return "Mains power";
    }
    const std::string state = state_text(*battery);
    if (state.empty()) {
      return std::format("Battery {} %", rounded(battery->percentage));
    }
    return std::format("Battery {} % · {}", rounded(battery->percentage), state);
  }

  Battery with_estimates(Battery battery, const Energy& energy) {
    if (energy.rate_w <= 0.0) {
      return battery;
    }
    if (battery.state == State::Discharging && battery.seconds_to_empty <= 0 && energy.now_wh > 0.0) {
      battery.seconds_to_empty = static_cast<std::int64_t>(energy.now_wh / energy.rate_w * 3600.0);
    }
    if (battery.state == State::Charging && battery.seconds_to_full <= 0 && energy.full_wh > energy.now_wh) {
      battery.seconds_to_full = static_cast<std::int64_t>((energy.full_wh - energy.now_wh) / energy.rate_w * 3600.0);
    }
    return battery;
  }

  std::optional<Health> health(double capacity, double full_wh, double design_wh) {
    Health out;
    out.full_wh = std::max(0.0, full_wh);
    out.design_wh = std::max(0.0, design_wh);
    if (capacity > 0.0) {
      out.percent = std::clamp(capacity, 0.0, 100.0);
      return out;
    }
    if (full_wh > 0.0 && design_wh > 0.0) {
      // A re-learned full charge can exceed the design figure.
      out.percent = std::clamp(full_wh / design_wh * 100.0, 0.0, 100.0);
      return out;
    }
    return std::nullopt;
  }

  std::string health_detail(const Health& health) {
    if (health.full_wh <= 0.0 || health.design_wh <= 0.0) {
      return {};
    }
    return std::format("{:.1f} Wh of {:.1f} Wh design", health.full_wh, health.design_wh);
  }

  int brightness_step(int raw, int maximum, int steps, double minimum) {
    if (maximum <= 0 || steps == 0) {
      return raw;
    }
    const int floor = static_cast<int>(std::lround(std::clamp(minimum, 0.0, 1.0) * maximum));
    const double current = static_cast<double>(raw) / maximum;
    int target = static_cast<int>(std::lround((current + kBrightnessStep * steps) * maximum));
    // At least one raw step the way the scroll goes.
    if (steps > 0) {
      target = std::max(target, raw + 1);
    } else {
      target = std::min(target, raw - 1);
    }
    return std::clamp(target, floor, maximum);
  }

  std::vector<RateChoice> rate_choices(const std::vector<Mode>& modes, std::size_t current) {
    std::vector<RateChoice> out;
    if (current >= modes.size()) {
      return out;
    }
    const Mode& now = modes[current];
    for (std::size_t i = 0; i < modes.size(); ++i) {
      const Mode& mode = modes[i];
      if (mode.width != now.width || mode.height != now.height || mode.refresh_mhz <= 0) {
        continue;
      }
      const auto same = std::ranges::find_if(out, [&mode](const RateChoice& choice) {
        return choice.refresh_mhz == mode.refresh_mhz;
      });
      if (same != out.end()) {
        // The current mode wins a tie, so the selection shows the rate in use.
        if (i == current) {
          same->mode_index = i;
          same->current = true;
        }
        continue;
      }
      out.push_back({mode.refresh_mhz, {}, i, i == current});
    }
    std::ranges::sort(out, {}, &RateChoice::refresh_mhz);

    // Whole hertz, unless two rates would then read the same (59.94 and 60.00).
    const auto whole = [](int mhz) { return static_cast<int>(std::lround(mhz / 1000.0)); };
    for (std::size_t i = 0; i < out.size(); ++i) {
      const bool clash = (i > 0 && whole(out[i - 1].refresh_mhz) == whole(out[i].refresh_mhz))
          || (i + 1 < out.size() && whole(out[i + 1].refresh_mhz) == whole(out[i].refresh_mhz));
      out[i].label = clash ? std::format("{:.2f} Hz", out[i].refresh_mhz / 1000.0)
                           : std::format("{} Hz", whole(out[i].refresh_mhz));
    }
    return out;
  }

} // namespace shelly::battery
