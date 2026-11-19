// PWR-11 to PWR-17, PWR-20 to PWR-23 (TEST-01): the idle state machine with a fake clock,
// including power-source changes and controller deferral, and what counts as controller
// input (docs/parity/idle.md).
#include "core/gamepad.hpp"
#include "core/idle.hpp"

#include <catch2/catch_test_macros.hpp>
#include <linux/input-event-codes.h>
#include <vector>

namespace idle = shelly::idle;
namespace gamepad = shelly::gamepad;

namespace {

  constexpr idle::Ms kSecond = 1000;
  constexpr idle::Ms kMinute = 60 * kSecond;

  // The defaults of Appendix A: battery 5 and 15 minutes, mains 10 minutes and never.
  idle::Settings defaults() {
    return idle::Settings{
        .battery = {.screen_off = 300, .suspend = 900}, .plugged_in = {.screen_off = 600, .suspend = 0}
    };
  }

  idle::Effects screens_off() { return idle::Effects{.screens_off = true}; }
  idle::Effects screens_on() { return idle::Effects{.screens_on = true}; }
  idle::Effects lock() { return idle::Effects{.lock = true}; }
  idle::Effects suspend() { return idle::Effects{.suspend = true}; }

} // namespace

TEST_CASE("Idle registers each distinct timeout of the sources that can apply", "[idle]") {
  idle::Machine machine;
  machine.configure(defaults(), true);
  CHECK(machine.timeouts() == std::vector<std::int64_t>{300, 600, 900});

  // PWR-14: without a battery only the Plugged in pair applies, and Never is no timeout.
  machine.configure(defaults(), false);
  CHECK(machine.timeouts() == std::vector<std::int64_t>{600});
  CHECK_FALSE(machine.set_on_battery(true, 0).any());
  CHECK(machine.current() == idle::Timeouts{600, 0});

  // Shared values are registered once.
  machine.configure(idle::Settings{.battery = {300, 300}, .plugged_in = {300, 0}}, true);
  CHECK(machine.timeouts() == std::vector<std::int64_t>{300});
}

TEST_CASE("Screens go off at their timeout and the session locks 2 seconds later", "[idle]") {
  idle::Machine machine;
  machine.configure(defaults(), true);
  machine.set_on_battery(false, 0);

  // A timeout of the other source is not acted on.
  CHECK_FALSE(machine.idled(300, 5 * kMinute).any());
  CHECK(machine.idled(600, 10 * kMinute) == screens_off());
  CHECK(machine.screens_off());
  REQUIRE(machine.deadline() == 10 * kMinute + idle::kLockAfterScreenOffMs);
  CHECK_FALSE(machine.tick(10 * kMinute + 1999).any());
  CHECK(machine.tick(10 * kMinute + 2000) == lock());
  CHECK_FALSE(machine.deadline().has_value());

  // Activity: the screens come back on.
  CHECK(machine.resumed() == screens_on());
  CHECK_FALSE(machine.screens_off());
}

TEST_CASE("Activity within 2 seconds of screen-off cancels the lock", "[idle]") {
  idle::Machine machine;
  machine.configure(defaults(), true);
  CHECK(machine.idled(600, 0) == screens_off());
  CHECK(machine.resumed() == screens_on());
  CHECK_FALSE(machine.deadline().has_value());
  CHECK_FALSE(machine.tick(5 * kSecond).any());

  // So does controller input (PWR-23).
  CHECK(machine.idled(600, 10 * kMinute) == screens_off());
  CHECK(machine.controller_input(10 * kMinute + kSecond) == screens_on());
  CHECK_FALSE(machine.tick(10 * kMinute + 3 * kSecond).lock);
}

TEST_CASE("Screen-off and suspend are independent, and Never does nothing", "[idle]") {
  idle::Machine machine;
  machine.configure(defaults(), true);
  machine.set_on_battery(true, 0);
  CHECK(machine.idled(300, 5 * kMinute) == screens_off());
  CHECK(machine.tick(5 * kMinute + 2 * kSecond) == lock());
  CHECK(machine.idled(900, 15 * kMinute) == suspend());
  CHECK(machine.done(idle::Machine::Action::Suspend));

  // PWR-15: Never for screen-off on battery; suspend still comes.
  machine.configure(idle::Settings{.battery = {0, 120}, .plugged_in = {0, 0}}, true);
  machine.set_on_battery(true, 0);
  CHECK(machine.timeouts() == std::vector<std::int64_t>{120});
  CHECK(machine.idled(120, 2 * kMinute) == suspend());
  CHECK_FALSE(machine.screens_off());

  // Both at the same time: screens off first, then suspend.
  machine.configure(idle::Settings{.battery = {60, 60}, .plugged_in = {60, 60}}, true);
  const idle::Effects both = machine.idled(60, kMinute);
  CHECK(both.screens_off);
  CHECK(both.suspend);
}

TEST_CASE("A change of power source applies at once, against the time already idle", "[idle]") {
  idle::Machine machine;
  machine.configure(defaults(), true);
  machine.set_on_battery(false, 0);

  // PWR-13: 7 minutes idle on mains (10), then unplugged (5): screens off at once.
  CHECK_FALSE(machine.idled(300, 5 * kMinute).any());
  CHECK(machine.set_on_battery(true, 7 * kMinute) == screens_off());

  // Plugged in again with the screens off: they stay off until activity (point 2).
  CHECK_FALSE(machine.set_on_battery(false, 8 * kMinute).screens_on);
  CHECK(machine.screens_off());
  CHECK(machine.resumed() == screens_on());

  // Not yet idle long enough for the new source: nothing until its notification fires.
  CHECK_FALSE(machine.idled(300, 20 * kMinute).any());
  CHECK_FALSE(machine.set_on_battery(false, 21 * kMinute).any());
  CHECK(machine.idled(600, 25 * kMinute) == screens_off());
}

TEST_CASE("Controller input holds the actions back for their timeout", "[idle]") {
  idle::Machine machine;
  machine.configure(defaults(), true);
  machine.set_on_battery(true, 0);

  // PWR-23: idle for 5 minutes per the compositor, but the controller was used 1 minute ago.
  CHECK_FALSE(machine.controller_input(4 * kMinute).any());
  CHECK_FALSE(machine.idled(300, 5 * kMinute).any());
  REQUIRE(machine.deadline() == 4 * kMinute + 300 * kSecond);
  CHECK_FALSE(machine.tick(9 * kMinute - 1).any());

  // Used again before the check: the check moves.
  CHECK_FALSE(machine.controller_input(8 * kMinute).any());
  CHECK(machine.deadline() == 13 * kMinute);
  CHECK_FALSE(machine.tick(9 * kMinute).any());
  CHECK(machine.tick(13 * kMinute) == screens_off());

  // Activity before a deferred check cancels it.
  machine.resumed();
  CHECK_FALSE(machine.controller_input(20 * kMinute).any());
  CHECK_FALSE(machine.idled(300, 21 * kMinute).any());
  REQUIRE(machine.deadline().has_value());
  machine.resumed();
  CHECK_FALSE(machine.deadline().has_value());

  // Suspend is held back the same way (PWR-20).
  machine.configure(idle::Settings{.battery = {0, 900}, .plugged_in = {0, 900}}, true);
  CHECK_FALSE(machine.controller_input(10 * kMinute).any());
  CHECK_FALSE(machine.idled(900, 15 * kMinute).any());
  CHECK(machine.tick(25 * kMinute) == suspend());
}

TEST_CASE("Controller input turns screens Shelly turned off back on, and they go off again later", "[idle]") {
  idle::Machine machine;
  machine.configure(defaults(), true);
  machine.set_on_battery(true, 0);
  CHECK(machine.idled(300, 5 * kMinute) == screens_off());
  CHECK(machine.tick(5 * kMinute + 2 * kSecond) == lock());

  CHECK(machine.controller_input(6 * kMinute) == screens_on());
  CHECK_FALSE(machine.screens_off());
  // The compositor still sees the seat idle: off again once the controller is still for 5 min.
  REQUIRE(machine.deadline() == 11 * kMinute);
  CHECK(machine.tick(11 * kMinute) == screens_off());
  CHECK(machine.tick(11 * kMinute + 2 * kSecond) == lock());
}

TEST_CASE("Inhibits hold every action, and a release restarts what has not run", "[idle]") {
  idle::Machine machine;
  machine.configure(defaults(), true);
  machine.set_on_battery(true, 0);

  machine.set_inhibited(true);
  CHECK_FALSE(machine.idled(300, 5 * kMinute).any());
  CHECK_FALSE(machine.idled(900, 15 * kMinute).any());
  CHECK_FALSE(machine.tick(16 * kMinute).any());

  // On release every notification is made anew: none is idle any more.
  machine.set_inhibited(false);
  const std::vector<std::int64_t> restart = machine.restartable();
  CHECK(restart == std::vector<std::int64_t>{300, 600, 900});
  machine.restarted(restart);
  CHECK_FALSE(machine.tick(17 * kMinute).any());
  CHECK(machine.idled(300, 22 * kMinute) == screens_off());

  // An action that ran keeps its notification, so the activity that undoes it still comes.
  machine.set_inhibited(true);
  machine.set_inhibited(false);
  CHECK(machine.restartable() == std::vector<std::int64_t>{600, 900});
}

TEST_CASE("Waking from sleep and new settings start everything over", "[idle]") {
  idle::Machine machine;
  machine.configure(defaults(), true);
  machine.set_on_battery(true, 0);
  CHECK(machine.idled(300, 5 * kMinute) == screens_off());
  CHECK(machine.tick(5 * kMinute + 2 * kSecond) == lock());
  CHECK(machine.idled(900, 15 * kMinute) == suspend());

  CHECK(machine.woke() == screens_on());
  CHECK_FALSE(machine.done(idle::Machine::Action::Suspend));
  CHECK(machine.idled(300, 30 * kMinute) == screens_off());

  CHECK(machine.configure(defaults(), true) == screens_on());
  CHECK_FALSE(machine.configure(defaults(), true).any());
}

TEST_CASE("Controller buttons count; axes only beyond their dead zone", "[idle][gamepad]") {
  gamepad::Filter filter;
  // A stick resting off centre, a trigger, and a hat.
  filter.add_axis(ABS_X, gamepad::Axis{.minimum = -32768, .maximum = 32767, .flat = 128, .value = 900});
  filter.add_axis(ABS_Z, gamepad::Axis{.minimum = 0, .maximum = 255, .flat = 0, .value = 0});
  filter.add_axis(ABS_HAT0X, gamepad::Axis{.minimum = -1, .maximum = 1, .flat = 0, .value = 0});

  CHECK(filter.event(EV_KEY, BTN_SOUTH, 1));
  CHECK(filter.event(EV_KEY, BTN_SOUTH, 0));
  CHECK_FALSE(filter.event(EV_SYN, SYN_REPORT, 0));
  CHECK_FALSE(filter.event(EV_MSC, MSC_SCAN, 4));

  // PWR-22: drift around where it rests is noise; 10 % of the range is the dead zone.
  CHECK(gamepad::dead_zone(gamepad::Axis{.minimum = -32768, .maximum = 32767}) == 6554);
  CHECK_FALSE(filter.event(EV_ABS, ABS_X, 2500));
  CHECK_FALSE(filter.event(EV_ABS, ABS_X, -4000));
  CHECK(filter.event(EV_ABS, ABS_X, 20000));
  // The new position is where it is measured from.
  CHECK_FALSE(filter.event(EV_ABS, ABS_X, 22000));
  CHECK(filter.event(EV_ABS, ABS_X, 0));

  CHECK_FALSE(filter.event(EV_ABS, ABS_Z, 20));
  CHECK(filter.event(EV_ABS, ABS_Z, 200));

  // A hat counts on every step.
  CHECK(gamepad::dead_zone(gamepad::Axis{.minimum = -1, .maximum = 1}) == 0);
  CHECK(filter.event(EV_ABS, ABS_HAT0X, 1));
  CHECK_FALSE(filter.event(EV_ABS, ABS_HAT0X, 1));
  CHECK(filter.event(EV_ABS, ABS_HAT0X, 0));

  // The driver's own dead zone wins when it is larger.
  CHECK(gamepad::dead_zone(gamepad::Axis{.minimum = 0, .maximum = 1000, .flat = 300}) == 300);

  // An axis the device never declared is taken as resting where first seen.
  CHECK_FALSE(filter.event(EV_ABS, ABS_RX, 50));
  CHECK(filter.event(EV_ABS, ABS_RX, 51));
}
