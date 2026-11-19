#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <vector>

// The idle state machine (§6.9, PWR-11 to PWR-17, PWR-20 to PWR-23; docs/parity/idle.md):
// pure logic with the time passed in, so it is tested with a fake clock (TEST-01). The
// idle service feeds it the compositor's ext-idle-notify events, the power source, the
// ScreenSaver inhibits and controller input, and carries out the effects it returns.
//
// The compositor counts idle time. The service registers one idle notification for each
// distinct timeout of both power sources, all made at the same moment (timeouts()), so
// when the source changes the other pair has counted from the same point, and its
// timeouts apply "measured against the time already spent idle" (PWR-13).
namespace shelly::idle {

  // Monotonic milliseconds.
  using Ms = std::int64_t;

  // PWR-17: the session locks this long after an idle timeout turned the screens off.
  // [ASSUMED] in one place, cheap to change.
  inline constexpr Ms kLockAfterScreenOffMs = 2000;

  // One power source's pair, in seconds; 0 is Never (PWR-15).
  struct Timeouts {
    std::int64_t screen_off = 0;
    std::int64_t suspend = 0;

    bool operator==(const Timeouts&) const = default;
  };

  // PWR-01 to PWR-04.
  struct Settings {
    Timeouts battery;
    Timeouts plugged_in;

    bool operator==(const Settings&) const = default;
  };

  // What the service is to do now. Several may be set at once; they are carried out in
  // the order of the fields.
  struct Effects {
    bool screens_on = false;  // Undo Shelly's screen-off (PWR-11).
    bool screens_off = false; // Turn every screen off (PWR-11).
    bool suspend = false;     // Suspend, locking first as the lock screen says (PWR-12).
    bool lock = false;        // Lock the session, without a transition (PWR-17).

    [[nodiscard]] bool any() const { return screens_on || screens_off || suspend || lock; }
    bool operator==(const Effects&) const = default;
  };

  class Machine {
  public:
    enum class Action { ScreenOff, Suspend };

    // New timeouts, or a battery that came or went (PWR-14: without one the Plugged in
    // pair always applies). Everything starts over: the service makes every notification
    // anew. Screens Shelly turned off come back on.
    Effects configure(const Settings& settings, bool has_battery);

    // The timeouts to register with the compositor, in seconds, ascending, without
    // duplicates or Never.
    [[nodiscard]] std::vector<std::int64_t> timeouts() const;

    // The pair in effect now.
    [[nodiscard]] Timeouts current() const;
    [[nodiscard]] bool on_battery() const { return on_battery_; }

    // PWR-13: the power source. Applies at once, against the time already idle.
    Effects set_on_battery(bool on_battery, Ms now);

    // The compositor reports the seat idle for `timeout` seconds (one notification).
    Effects idled(std::int64_t timeout, Ms now);
    // The compositor reports activity: everything is undone and waits again.
    Effects resumed();

    // PWR-20 to PWR-23: real input from a game controller.
    Effects controller_input(Ms now);

    // A deadline() came due.
    Effects tick(Ms now);
    // When tick() must run next: a deferred action's check, or the lock of PWR-17.
    [[nodiscard]] std::optional<Ms> deadline() const;

    // ScreenSaver or logind idle inhibits (after the release debounce). While inhibited
    // no action runs; idled notifications stay idled.
    void set_inhibited(bool inhibited);
    [[nodiscard]] bool inhibited() const { return inhibited_; }

    // The timeouts whose notifications are made anew when an inhibit ends, so their
    // countdown starts at the release: every one except the timeouts of actions that have
    // run, whose notification must stay to report the activity that undoes them.
    [[nodiscard]] std::vector<std::int64_t> restartable() const;
    // The service made these notifications anew: they are no longer idle.
    void restarted(const std::vector<std::int64_t>& timeouts);

    // Back from sleep (docs/parity/idle.md, point 10): screens Shelly turned off come on,
    // and every notification is made anew.
    Effects woke();

    // Shelly has the screens off.
    [[nodiscard]] bool screens_off() const { return screens_off_; }
    [[nodiscard]] bool done(Action action) const { return done_[index(action)]; }

  private:
    static constexpr std::size_t index(Action action) { return action == Action::ScreenOff ? 0 : 1; }
    [[nodiscard]] std::int64_t timeout_of(Action action) const;
    // The moment `action` may run when its timeout is idle, given controller input
    // (PWR-23); nothing when no controller input holds it back at `now`.
    [[nodiscard]] std::optional<Ms> held_until(Action action, Ms now) const;
    Effects evaluate(Ms now);
    Effects reset();

    Settings settings_;
    bool has_battery_ = false;
    bool on_battery_ = false;
    bool inhibited_ = false;
    std::set<std::int64_t> idle_; // Timeouts the compositor reports idle.
    std::array<bool, 2> done_{};  // The action ran and waits for activity.
    bool screens_off_ = false;
    std::optional<Ms> lock_at_;    // PWR-17.
    std::optional<Ms> controller_; // Last real controller input.
  };

} // namespace shelly::idle
