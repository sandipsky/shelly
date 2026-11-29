// PWR-05 to PWR-08, PWR-30 to PWR-38 (TEST-01): the refresh rate and power profile of each
// power source, from plain values: which display counts, which rates it offers, and when
// a rate or a profile is applied.
#include "core/power_mode.hpp"

#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <string>
#include <vector>

namespace power_mode = shelly::power_mode;
using power_mode::Effects;
using power_mode::Machine;
using power_mode::Panel;
using power_mode::Rate;
using power_mode::Source;

namespace {

  // The owner's panel: 1920x1080 at 144 and 60 Hz, as the compositor lists it.
  constexpr std::size_t k144 = 0;
  constexpr std::size_t k60 = 1;

  Panel panel(std::size_t current = k144) {
    Panel out;
    out.name = "eDP-1";
    out.enabled = true;
    out.modes = {{1920, 1080, 144003}, {1920, 1080, 60001}};
    out.current = current;
    out.preferred = k144;
    return out;
  }

  const std::vector<std::string> kProfiles = {"power-saver", "balanced", "performance"};

  // 60 Hz and Power Saver on battery, 144 Hz and Performance on mains.
  power_mode::Settings settings() {
    return power_mode::Settings{.battery = {60, "power-saver"}, .plugged_in = {144, "performance"}};
  }

  Effects nothing() { return {}; }
  Effects mode(std::size_t index) { return Effects{.mode = index}; }
  Effects profile(std::string name) { return Effects{.profile = std::move(name)}; }

  // A machine that knows the settings, the panel and the daemon, but not the source yet.
  Machine ready(std::size_t current = k144, const std::string& active = "balanced") {
    Machine machine;
    CHECK(machine.configure(settings()) == nothing());
    CHECK(machine.set_panel(panel(current)) == nothing());
    CHECK(machine.set_profiles(kProfiles, active) == nothing());
    return machine;
  }

} // namespace

TEST_CASE("The built-in display is told by its connector", "[power-mode]") {
  // PWR-31
  CHECK(power_mode::is_builtin("eDP-1"));
  CHECK(power_mode::is_builtin("eDP-2"));
  CHECK(power_mode::is_builtin("LVDS-1"));
  CHECK(power_mode::is_builtin("DSI-1"));
  CHECK_FALSE(power_mode::is_builtin("DP-1"));
  CHECK_FALSE(power_mode::is_builtin("HDMI-A-1"));
  CHECK_FALSE(power_mode::is_builtin("HEADLESS-1"));
  CHECK_FALSE(power_mode::is_builtin(""));
}

TEST_CASE("Rates are the whole-hertz rates at the panel's resolution", "[power-mode]") {
  // PWR-32
  CHECK(power_mode::rates(panel()) == std::vector<Rate>{{60, k60, false}, {144, k144, true}});
  CHECK(power_mode::rates(panel(k60)) == std::vector<Rate>{{60, k60, true}, {144, k144, false}});

  SECTION("modes of another size do not count") {
    Panel mixed = panel();
    mixed.modes.push_back({1280, 720, 120000});
    mixed.modes.push_back({1920, 1080, 0}); // No fixed rate.
    CHECK(power_mode::rates(mixed) == std::vector<Rate>{{60, k60, false}, {144, k144, true}});
  }

  SECTION("rates that read the same are one entry, the nearest to the whole number") {
    Panel twins = panel();
    twins.modes = {{1920, 1080, 144000}, {1920, 1080, 59940}, {1920, 1080, 60000}};
    twins.current = 0;
    CHECK(power_mode::rates(twins) == std::vector<Rate>{{60, 2, false}, {144, 0, true}});
    CHECK(power_mode::mode_for(twins, 60) == std::optional<std::size_t>{2});

    // The mode in use stands for its rate, so asking for what is shown changes nothing.
    twins.current = 1;
    CHECK(power_mode::rates(twins) == std::vector<Rate>{{60, 1, true}, {144, 0, false}});
    CHECK(power_mode::mode_for(twins, 60) == std::optional<std::size_t>{1});
  }

  SECTION("a panel that is off lists the rates of its native size") {
    Panel off = panel();
    off.enabled = false;
    off.current.reset();
    off.modes.push_back({1280, 720, 120000});
    CHECK(power_mode::rates(off) == std::vector<Rate>{{60, k60, false}, {144, k144, false}});
    off.preferred.reset(); // Then the first mode's.
    CHECK(power_mode::rates(off) == std::vector<Rate>{{60, k60, false}, {144, k144, false}});
  }

  SECTION("a rate the panel lacks has no mode") {
    CHECK_FALSE(power_mode::mode_for(panel(), 165).has_value());
    CHECK_FALSE(power_mode::mode_for(panel(), 0).has_value());
    CHECK(power_mode::rates(Panel{}).empty());
  }
}

TEST_CASE("Nothing is applied before the power source is known", "[power-mode]") {
  // PWR-36: no guess at startup, so the display is never switched twice.
  Machine machine = ready();
  CHECK(machine.source() == Source::Unknown);
  CHECK(machine.set_source(Source::Unknown) == nothing());
  CHECK(machine.set_panel(panel(k60)) == nothing());
  CHECK(machine.set_profiles(kProfiles, "power-saver") == nothing());
}

TEST_CASE("Starting applies the values of the source the machine is on", "[power-mode]") {
  // PWR-33: whatever source the last session ended on.
  SECTION("on battery") {
    Machine machine = ready();
    CHECK(machine.set_source(Source::Battery) == Effects{.mode = k60, .profile = "power-saver"});
  }
  SECTION("on mains power") {
    Machine machine = ready(k60, "power-saver");
    CHECK(machine.set_source(Source::Mains) == Effects{.mode = k144, .profile = "performance"});
  }
  SECTION("what is already in effect is not set again") {
    Machine machine = ready(k144, "performance");
    CHECK(machine.set_source(Source::Mains) == nothing());
  }
}

TEST_CASE("Unplugging and plugging in switch to the other pair", "[power-mode]") {
  // PWR-30
  Machine machine = ready(k144, "performance");
  CHECK(machine.set_source(Source::Mains) == nothing());

  CHECK(machine.set_source(Source::Battery) == Effects{.mode = k60, .profile = "power-saver"});
  // The compositor and the daemon report the change: nothing more to do.
  CHECK(machine.set_panel(panel(k60)) == nothing());
  CHECK(machine.set_profiles(kProfiles, "power-saver") == nothing());

  CHECK(machine.set_source(Source::Mains) == Effects{.mode = k144, .profile = "performance"});
  CHECK(machine.set_panel(panel(k144)) == nothing());
  CHECK(machine.set_profiles(kProfiles, "performance") == nothing());

  // The same source reported again is not a change.
  CHECK(machine.set_source(Source::Mains) == nothing());
}

TEST_CASE("A charger pulled and put back before the display has changed ends on the right rate", "[power-mode]") {
  // PWR-30: the compositor reports a mode change a moment after it is asked for; until
  // then the panel still lists the old mode, and the mode asked for is what counts.
  Machine machine = ready(k144, "performance");
  CHECK(machine.set_source(Source::Mains) == nothing());

  CHECK(machine.set_source(Source::Battery) == Effects{.mode = k60, .profile = "power-saver"});
  CHECK(machine.set_profiles(kProfiles, "power-saver") == nothing());
  // Back on mains while the panel still says 144 Hz: 144 Hz is asked for again.
  CHECK(machine.set_source(Source::Mains) == Effects{.mode = k144, .profile = "performance"});
  CHECK(machine.set_profiles(kProfiles, "performance") == nothing());
  // And once more on battery, still without a word from the panel.
  CHECK(machine.set_source(Source::Battery) == Effects{.mode = k60, .profile = "power-saver"});
  CHECK(machine.set_profiles(kProfiles, "power-saver") == nothing());
  // The same source again asks for nothing twice.
  CHECK(machine.set_source(Source::Battery) == nothing());

  // The panel reports the changes one after the other: nothing more to do.
  CHECK(machine.set_panel(panel(k60)) == nothing());
  CHECK(machine.set_panel(panel(k144)) == nothing());
  CHECK(machine.set_panel(panel(k60)) == nothing());
  // From here on its own report is what is in effect.
  CHECK(machine.set_source(Source::Mains) == Effects{.mode = k144, .profile = "performance"});
}

TEST_CASE("\"Don't change\" leaves the rate and the profile alone", "[power-mode]") {
  // PWR-05 to PWR-08: the defaults.
  Machine machine;
  CHECK(machine.configure(power_mode::Settings{}) == nothing());
  CHECK(machine.set_panel(panel()) == nothing());
  CHECK(machine.set_profiles(kProfiles, "balanced") == nothing());
  CHECK(machine.set_source(Source::Battery) == nothing());
  CHECK(machine.set_source(Source::Mains) == nothing());

  // One of the two set, the other not.
  CHECK(machine.configure({.battery = {60, "unchanged"}, .plugged_in = {0, "performance"}}) == profile("performance"));
  CHECK(machine.set_profiles(kProfiles, "performance") == nothing());
  CHECK(machine.set_source(Source::Battery) == mode(k60));
}

TEST_CASE("A rate or profile chosen by hand stays until the next change of source", "[power-mode]") {
  // PWR-35: the Battery popup's rows are not fought.
  Machine machine = ready();
  CHECK(machine.set_source(Source::Battery) == Effects{.mode = k60, .profile = "power-saver"});
  CHECK(machine.set_panel(panel(k60)) == nothing());
  CHECK(machine.set_profiles(kProfiles, "power-saver") == nothing());

  CHECK(machine.set_panel(panel(k144)) == nothing());
  CHECK(machine.set_profiles(kProfiles, "performance") == nothing());

  // A mode change during which the panel has no current mode for a moment is not the
  // panel coming on.
  Panel between = panel(k144);
  between.current.reset();
  CHECK(machine.set_panel(between) == nothing());
  CHECK(machine.set_panel(panel(k144)) == nothing());

  // UPower restarting is not a change of source either.
  CHECK(machine.set_source(Source::Unknown) == nothing());
  CHECK(machine.set_source(Source::Battery) == nothing());

  CHECK(machine.set_source(Source::Mains) == nothing()); // Already 144 Hz and Performance.
  CHECK(machine.set_source(Source::Battery) == Effects{.mode = k60, .profile = "power-saver"});
}

TEST_CASE("A changed setting applies at once when it is the current source's", "[power-mode]") {
  // CFG-06
  Machine machine = ready(k144, "performance");
  CHECK(machine.set_source(Source::Mains) == nothing());

  power_mode::Settings changed = settings();
  changed.battery = {144, "balanced"}; // The other source: later.
  CHECK(machine.configure(changed) == nothing());

  changed.plugged_in.refresh_hz = 60;
  CHECK(machine.configure(changed) == mode(k60));
  CHECK(machine.set_panel(panel(k60)) == nothing());

  changed.plugged_in.profile = "balanced";
  CHECK(machine.configure(changed) == profile("balanced"));
  CHECK(machine.set_profiles(kProfiles, "balanced") == nothing());

  // Back to "Don't change": what is in effect stays.
  changed.plugged_in = {};
  CHECK(machine.configure(changed) == nothing());

  // The same settings again apply nothing, even after a change by hand.
  CHECK(machine.set_panel(panel(k144)) == nothing());
  CHECK(machine.configure(changed) == nothing());
}

TEST_CASE("A rate waits for the built-in display, and a display coming on takes it", "[power-mode]") {
  // PWR-34
  Machine machine;
  machine.configure(settings());
  machine.set_profiles(kProfiles, "power-saver");

  SECTION("no built-in display at all: only the profile") {
    CHECK(machine.set_source(Source::Mains) == profile("performance"));
    CHECK(machine.set_profiles(kProfiles, "performance") == nothing());
    CHECK(machine.set_source(Source::Battery) == profile("power-saver"));
  }

  SECTION("the lid opens later") {
    Panel closed = panel();
    closed.enabled = false;
    closed.current.reset();
    CHECK(machine.set_panel(closed) == nothing());
    CHECK(machine.set_source(Source::Battery) == nothing());
    CHECK(machine.set_panel(panel(k144)) == mode(k60));
    CHECK(machine.set_panel(panel(k60)) == nothing());
  }

  SECTION("a panel that was off comes back at the compositor's own rate") {
    CHECK(machine.set_panel(panel(k144)) == nothing());
    CHECK(machine.set_source(Source::Battery) == mode(k60));
    CHECK(machine.set_panel(panel(k60)) == nothing());

    Panel closed = panel(k60);
    closed.enabled = false;
    closed.current.reset();
    CHECK(machine.set_panel(closed) == nothing());
    CHECK(machine.set_panel(panel(k144)) == mode(k60));

    // Gone from the list and back, the same.
    CHECK(machine.set_panel(panel(k60)) == nothing());
    CHECK(machine.set_panel(std::nullopt) == nothing());
    CHECK(machine.set_panel(panel(k144)) == mode(k60));
  }

  SECTION("on with a custom mode: the rate waits for a listed one") {
    Panel custom = panel();
    custom.current.reset();
    CHECK(machine.set_panel(custom) == nothing());
    CHECK(machine.set_source(Source::Battery) == nothing());
    CHECK(machine.set_panel(panel(k144)) == mode(k60));
  }
}

TEST_CASE("A profile waits for the daemon, and a daemon that appears takes it", "[power-mode]") {
  // PWR-34
  Machine machine;
  machine.configure(settings());
  machine.set_panel(panel(k60));
  CHECK(machine.set_source(Source::Battery) == nothing());

  CHECK(machine.set_profiles(kProfiles, "balanced") == profile("power-saver"));
  CHECK(machine.set_profiles(kProfiles, "power-saver") == nothing());

  // The daemon restarts with its own idea of the profile.
  CHECK(machine.set_profiles({}, "") == nothing());
  CHECK(machine.set_profiles(kProfiles, "balanced") == profile("power-saver"));
}

TEST_CASE("What the machine does not offer is reported, not tried", "[power-mode]") {
  // PWR-37
  Machine machine;
  machine.configure({.battery = {165, "performance"}, .plugged_in = {}});
  machine.set_panel(panel());
  machine.set_profiles({"power-saver", "balanced"}, "balanced");

  Effects expected;
  expected.rate_not_offered = 165;
  expected.profile_not_offered = "performance";
  CHECK(machine.set_source(Source::Battery) == expected);
  // Reported once, not at every event that follows.
  CHECK(machine.set_panel(panel(k60)) == nothing());
  CHECK(machine.set_profiles({"power-saver", "balanced"}, "power-saver") == nothing());
}

TEST_CASE("The rate waits while Shelly has the screens off", "[power-mode]") {
  // PWR-38: a mode change must not light a screen that idle turned off.
  Machine machine = ready(k144, "performance");
  CHECK(machine.set_source(Source::Mains) == nothing());

  CHECK(machine.set_screens_off(true) == nothing());
  CHECK(machine.set_source(Source::Battery) == profile("power-saver")); // The profile does not wait.
  CHECK(machine.set_screens_off(false) == mode(k60));

  // Plugged in and unplugged again while off: only the last source counts.
  CHECK(machine.set_panel(panel(k60)) == nothing());
  CHECK(machine.set_profiles(kProfiles, "power-saver") == nothing());
  CHECK(machine.set_screens_off(true) == nothing());
  CHECK(machine.set_source(Source::Mains) == profile("performance"));
  CHECK(machine.set_profiles(kProfiles, "performance") == nothing());
  CHECK(machine.set_source(Source::Battery) == profile("power-saver"));
  CHECK(machine.set_screens_off(false) == nothing()); // Still 60 Hz.
}
