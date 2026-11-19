#pragma once

#include "core/config/store.hpp"

#include <functional>
#include <optional>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>
#include <vector>

namespace shelly::services {

  // Whether the session is locked, as everything outside the lock screen sees it
  // (LOCK-09, LOCK-24; docs/parity/lockscreen.md). The lock screen itself is UI
  // (ui/lock/), so it registers here how to lock; the session actions, IPC and logind go
  // through this service, and toasts, the OSD and panels follow its state.
  class LockService {
  public:
    enum class State {
      Unlocked,
      Locking,   // Asked for: capturing the desktop, or waiting for the compositor.
      Locked,    // The compositor says the session is locked.
      Unlocking, // The password was accepted; the unlock animation runs.
    };

    // Starts a lock; why it cannot, or nothing. `instant`: no capture and no transition.
    using Locker = std::function<std::optional<std::string>(bool instant)>;

    explicit LockService(config::Store& config);
    ~LockService();
    LockService(const LockService&) = delete;
    LockService& operator=(const LockService&) = delete;

    // Set by the lock screen.
    void set_locker(Locker locker) { locker_ = std::move(locker); }
    // Whether the compositor offers ext-session-lock-v1 (LOCK-20).
    void set_supported(bool supported);
    // Set by the idle service while it holds the screens off (PWR-11). A lock taken then
    // has no transition (LOCK-07, PWR-17).
    void set_screens_off(bool off) { screens_off_ = off; }
    [[nodiscard]] bool screens_off() const { return screens_off_; }

    // [lockscreen] enabled.
    [[nodiscard]] bool enabled() const;
    // [lockscreen] enabled and lock_before_suspend.
    [[nodiscard]] bool lock_before_suspend() const;
    // Why locking cannot work here: off, or no protocol. Nothing when it can.
    [[nodiscard]] std::optional<std::string> unavailable_reason() const;

    // LOCK-09: locks the session; why it cannot, or nothing. Locking while already locked
    // or locking does nothing and succeeds.
    std::optional<std::string> lock();

    // Locks if needed, then runs `then` once the lock is shown on every output (suspend
    // with lock first, PWR-12; docs/parity/session.md, point 1). When the lock cannot
    // happen or ends first, `then` is dropped. A later call replaces an earlier one.
    void lock_then(std::function<void()> then);

    [[nodiscard]] State state() const { return state_; }
    // A lock is asked for or held: toasts, the OSD and panels stay away (LOCK-24).
    [[nodiscard]] bool active() const { return state_ != State::Unlocked; }
    // Every lock window shows its finished lock screen.
    [[nodiscard]] bool shown() const { return shown_; }

    // Reported by the lock screen.
    void set_state(State state);
    void set_shown(bool shown);

    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    void run_pending();

    config::Store& config_;
    Locker locker_;
    bool supported_ = false;
    bool screens_off_ = false;
    State state_ = State::Unlocked;
    bool shown_ = false;
    std::function<void()> then_;
    sigc::connection pending_idle_;
    sigc::signal<void()> signal_changed_;
  };

} // namespace shelly::services
