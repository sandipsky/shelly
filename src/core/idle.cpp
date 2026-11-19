#include "core/idle.hpp"

#include <algorithm>

namespace shelly::idle {

  namespace {

    constexpr Ms kMsPerSecond = 1000;

  } // namespace

  Effects Machine::configure(const Settings& settings, bool has_battery) {
    settings_ = settings;
    has_battery_ = has_battery;
    return reset();
  }

  std::vector<std::int64_t> Machine::timeouts() const {
    std::set<std::int64_t> all;
    const auto add = [&all](const Timeouts& pair) {
      for (const std::int64_t timeout : {pair.screen_off, pair.suspend}) {
        if (timeout > 0) {
          all.insert(timeout);
        }
      }
    };
    add(settings_.plugged_in);
    if (has_battery_) {
      add(settings_.battery);
    }
    return {all.begin(), all.end()};
  }

  Timeouts Machine::current() const { return has_battery_ && on_battery_ ? settings_.battery : settings_.plugged_in; }

  std::int64_t Machine::timeout_of(Action action) const {
    const Timeouts pair = current();
    return action == Action::ScreenOff ? pair.screen_off : pair.suspend;
  }

  Effects Machine::set_on_battery(bool on_battery, Ms now) {
    if (on_battery == on_battery_) {
      return {};
    }
    on_battery_ = on_battery;
    // PWR-13: the other pair's notifications have counted since the same moment. An
    // action that already ran stays done until activity (docs/parity/idle.md, point 2).
    return evaluate(now);
  }

  Effects Machine::idled(std::int64_t timeout, Ms now) {
    idle_.insert(timeout);
    return evaluate(now);
  }

  Effects Machine::resumed() { return reset(); }

  Effects Machine::controller_input(Ms now) {
    controller_ = now;
    Effects effects;
    // PWR-23: controller input while Shelly has the screens off turns them on and cancels
    // the lock of PWR-17. The compositor still sees the seat idle, so the screen-off comes
    // back once the controller has been still for its timeout.
    if (screens_off_) {
      effects.screens_on = true;
      screens_off_ = false;
      lock_at_.reset();
    }
    // Input just now holds every action back for its whole timeout (held_until), so
    // nothing can run here; deadline() says when to look again.
    done_ = {};
    return effects;
  }

  Effects Machine::tick(Ms now) { return evaluate(now); }

  std::optional<Ms> Machine::deadline() const {
    std::optional<Ms> next = lock_at_;
    const auto consider = [&next](Ms at) {
      if (!next || at < *next) {
        next = at;
      }
    };
    if (!inhibited_ && controller_) {
      for (const Action action : {Action::ScreenOff, Action::Suspend}) {
        const std::int64_t timeout = timeout_of(action);
        if (!done_[index(action)] && timeout > 0 && idle_.contains(timeout)) {
          consider(*controller_ + timeout * kMsPerSecond);
        }
      }
    }
    return next;
  }

  void Machine::set_inhibited(bool inhibited) { inhibited_ = inhibited; }

  std::vector<std::int64_t> Machine::restartable() const {
    std::vector<std::int64_t> out = timeouts();
    for (const Action action : {Action::ScreenOff, Action::Suspend}) {
      if (done_[index(action)]) {
        std::erase(out, timeout_of(action));
      }
    }
    return out;
  }

  void Machine::restarted(const std::vector<std::int64_t>& timeouts) {
    for (const std::int64_t timeout : timeouts) {
      idle_.erase(timeout);
    }
  }

  Effects Machine::woke() { return reset(); }

  std::optional<Ms> Machine::held_until(Action action, Ms now) const {
    if (!controller_) {
      return std::nullopt;
    }
    // PWR-23: `since = now - last controller input; if since < T: wait (T - since)`.
    const Ms until = *controller_ + timeout_of(action) * kMsPerSecond;
    if (until > now) {
      return until;
    }
    return std::nullopt;
  }

  Effects Machine::evaluate(Ms now) {
    Effects effects;
    for (const Action action : {Action::ScreenOff, Action::Suspend}) {
      const std::size_t i = index(action);
      const std::int64_t timeout = timeout_of(action);
      if (done_[i] || timeout <= 0 || inhibited_ || !idle_.contains(timeout) || held_until(action, now)) {
        continue;
      }
      done_[i] = true;
      if (action == Action::ScreenOff) {
        effects.screens_off = true;
        screens_off_ = true;
        lock_at_ = now + kLockAfterScreenOffMs;
      } else {
        effects.suspend = true;
      }
    }
    if (lock_at_ && *lock_at_ <= now) {
      effects.lock = true;
      lock_at_.reset();
    }
    return effects;
  }

  Effects Machine::reset() {
    Effects effects;
    effects.screens_on = screens_off_;
    screens_off_ = false;
    idle_.clear();
    done_ = {};
    lock_at_.reset();
    return effects;
  }

} // namespace shelly::idle
