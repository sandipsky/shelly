#pragma once

#include "core/glyphs.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// The pure part of the Battery widget and popup (BAT-01 to BAT-05; docs/parity/battery.md):
// glyphs, the low threshold, state and time text, health, brightness steps and the list
// of refresh rates. Unit-tested from plain values.
//
// Glyph and threshold rules are ported from the reference's src/dbus/upower/upower_service.cpp.
// Copyright (c) 2026 noctalia-dev, MIT licence (THIRD_PARTY_NOTICES.md).
namespace shelly::battery {

  // UPower's Device.State.
  enum class State : std::uint32_t {
    Unknown = 0,
    Charging = 1,
    Discharging = 2,
    Empty = 3,
    FullyCharged = 4,
    PendingCharge = 5,
    PendingDischarge = 6,
  };

  [[nodiscard]] State state_from_upower(std::int64_t value);

  // The battery the widget follows: UPower's display device, or the first system battery.
  struct Battery {
    double percentage = 0.0; // 0 to 100, as UPower reports it.
    State state = State::Unknown;
    std::int64_t seconds_to_empty = 0; // 0: unknown.
    std::int64_t seconds_to_full = 0;

    bool operator==(const Battery&) const = default;
  };

  // The reference's low threshold (BAT-04, [battery] warning_threshold): the widget
  // takes the error colour at or below it while not on mains.
  inline constexpr int kLowPercent = 10;
  // The popup's level bar turns to the error colour below this while discharging.
  inline constexpr int kPopupLowPercent = 20;

  [[nodiscard]] int rounded(double percentage);

  // The widget's glyph. Nothing (no battery) is the mains plug (BAT-05, D48).
  [[nodiscard]] glyphs::Glyph glyph(const std::optional<Battery>& battery);

  // Whether the level shows in the warning colour.
  [[nodiscard]] bool is_low(const Battery& battery);

  // "3 h 10 min", "3 h", "42 min", "<1 min".
  [[nodiscard]] std::string format_duration(std::int64_t seconds);

  // BAT-03 row 1: "Charging, 42 min until full", "3 h 10 min remaining", "Fully charged".
  // Empty for an unknown state.
  [[nodiscard]] std::string state_text(const Battery& battery);

  // The widget's tooltip: "Battery 87 % · 3 h 10 min remaining", or "Mains power".
  [[nodiscard]] std::string tooltip(const std::optional<Battery>& battery);

  // Times UPower leaves at 0, estimated from energy and rate as the reference does.
  struct Energy {
    double now_wh = 0.0;
    double full_wh = 0.0;
    double rate_w = 0.0;
  };
  [[nodiscard]] Battery with_estimates(Battery battery, const Energy& energy);

  // BAT-03 row 5: full-charge capacity as a share of the design capacity.
  struct Health {
    double percent = 0.0;
    double full_wh = 0.0;   // 0 when unknown.
    double design_wh = 0.0; // 0 when unknown.

    bool operator==(const Health&) const = default;
  };
  // UPower's Capacity when it has one, else the reference's EnergyFull / EnergyFullDesign;
  // nothing when neither is known.
  [[nodiscard]] std::optional<Health> health(double capacity, double full_wh, double design_wh);
  // "52.3 Wh of 57.0 Wh design"; empty without both figures.
  [[nodiscard]] std::string health_detail(const Health& health);

  // BAT-02: one scroll step on a backlight with `maximum` raw steps, 5 % of the range but
  // always at least one raw step in its direction, so coarse backlights do not stall.
  // `minimum` is the lowest fraction allowed. Returns the new raw value.
  [[nodiscard]] int brightness_step(int raw, int maximum, int steps, double minimum);

  // The reference's brightness floor ([brightness] minimum_brightness, BAT-04).
  inline constexpr double kMinimumBrightness = 0.0;
  inline constexpr double kBrightnessStep = 0.05;

  // BAT-03 row 4: the distinct refresh rates of the modes at the current size.
  struct Mode {
    int width = 0;
    int height = 0;
    int refresh_mhz = 0; // 0 for a mode without a fixed rate.

    bool operator==(const Mode&) const = default;
  };
  struct RateChoice {
    int refresh_mhz = 0;
    std::string label;      // "60 Hz", or "59.94 Hz" where two would read the same.
    std::size_t mode_index; // Into the mode list given.
    bool current = false;
  };
  [[nodiscard]] std::vector<RateChoice> rate_choices(const std::vector<Mode>& modes, std::size_t current);

} // namespace shelly::battery
