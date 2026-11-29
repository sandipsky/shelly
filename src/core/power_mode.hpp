#pragma once

#include "core/battery.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// What follows the power source besides the idle timeouts (§6.9, PWR-05 to PWR-08 and
// PWR-30 to PWR-38): the built-in display's refresh rate and the power profile, one pair
// for On battery and one for Plugged in. Pure logic, unit-tested from plain values: the
// service feeds it the settings, the power source, the built-in display and the profiles
// the daemon offers, and carries out what it returns.
//
// A value is applied when its cause arrives, not held: the power source becoming known
// (Shelly starting) or changing, the setting of the current source being changed, the
// built-in display coming on, the profiles daemon appearing. In between, a rate or
// profile chosen by hand stays (PWR-35).
namespace shelly::power_mode {

  // [power.*] power_profile: leave the profile as it is (PWR-06, PWR-08).
  inline constexpr std::string_view kUnchanged = "unchanged";

  // PWR-31: a laptop's own panel, told by its connector: eDP, LVDS or DSI.
  [[nodiscard]] bool is_builtin(std::string_view connector);

  // The built-in display as the compositor lists it.
  struct Panel {
    std::string name; // Connector name: "eDP-1".
    bool enabled = false;
    std::vector<battery::Mode> modes;
    std::optional<std::size_t> current;   // Into `modes`; nothing for a custom mode or none.
    std::optional<std::size_t> preferred; // The panel's native mode, when the compositor names one.

    bool operator==(const Panel&) const = default;
  };

  // A refresh rate in whole hertz, as the settings store it (PWR-05, PWR-07).
  struct Rate {
    int hz = 0;
    std::size_t mode_index = 0; // Into Panel::modes.
    bool current = false;

    bool operator==(const Rate&) const = default;
  };

  // The distinct rates at the panel's resolution, ascending: the resolution of its current
  // mode, else of its preferred mode, else of its first. Rates that read the same in whole
  // hertz (59.94 and 60.00) are one entry: the mode in use if it is one of them, otherwise
  // the one nearest the whole number.
  [[nodiscard]] std::vector<Rate> rates(const Panel& panel);

  // The mode that gives `hz`, or nothing when the panel does not offer that rate.
  [[nodiscard]] std::optional<std::size_t> mode_for(const Panel& panel, int hz);

  // What one power source asks for.
  struct Wanted {
    int refresh_hz = 0;              // 0: leave the rate as it is.
    std::string profile{kUnchanged}; // kUnchanged, or a profile's name: "power-saver".

    bool operator==(const Wanted&) const = default;
  };

  // PWR-05 to PWR-08.
  struct Settings {
    Wanted battery;
    Wanted plugged_in;

    bool operator==(const Settings&) const = default;
  };

  // Unknown until UPower has answered or is known to be away (PWR-36); never guessed, so
  // nothing is switched twice at startup.
  enum class Source { Unknown, Battery, Mains };

  // What the service is to do now.
  struct Effects {
    std::optional<std::size_t> mode = std::nullopt; // Switch the built-in display to this mode.
    std::string profile = {};                       // Make this profile the active one; empty: nothing.
    // Asked for but not on offer here, for the log (PWR-37).
    std::optional<int> rate_not_offered = std::nullopt;
    std::string profile_not_offered = {};

    [[nodiscard]] bool any() const {
      return mode.has_value() || !profile.empty() || rate_not_offered.has_value() || !profile_not_offered.empty();
    }
    bool operator==(const Effects&) const = default;
  };

  class Machine {
  public:
    // New settings. A changed value of the source in effect applies at once (CFG-06); the
    // other source's waits for its turn.
    Effects configure(const Settings& settings);

    // PWR-30, PWR-33: the power source. The first known one and every change apply both
    // values of that source. Unknown in between (UPower restarting) changes nothing.
    Effects set_source(Source source);

    // The built-in display; nothing when the machine has none. A rate that is due waits
    // for the panel to be on with a mode of its own; a panel that was off or away and
    // comes on takes the rate of the source in effect (PWR-34).
    Effects set_panel(std::optional<Panel> panel);

    // The profiles the daemon offers and the active one; none offered while it is away.
    // A daemon that appears takes the profile of the source in effect (PWR-34).
    Effects set_profiles(std::vector<std::string> offered, std::string active);

    // Shelly has the screens off (PWR-11): the rate waits until they are back on, so a
    // mode change never lights a screen that idle turned off (PWR-38).
    Effects set_screens_off(bool off);

    [[nodiscard]] Source source() const { return source_; }
    // The pair of the source in effect; the Plugged in pair while it is unknown.
    [[nodiscard]] const Wanted& current() const;
    [[nodiscard]] const std::optional<Panel>& panel() const { return panel_; }

  private:
    Effects evaluate();

    Settings settings_;
    Source source_ = Source::Unknown;
    Source last_known_ = Source::Unknown;
    std::optional<Panel> panel_;
    // A mode asked for that the panel has not reported yet. A compositor takes a moment
    // to change modes (Hyprland: over a second), and a charger may be pulled and put back
    // inside it: until the panel's next report, this is the mode taken to be in effect.
    std::optional<std::size_t> requested_;
    std::vector<std::string> offered_;
    std::string active_;
    bool screens_off_ = false;
    bool rate_due_ = false;
    bool profile_due_ = false;
  };

} // namespace shelly::power_mode
