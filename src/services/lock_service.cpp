#include "services/lock_service.hpp"

#include "core/log.hpp"

#include <glibmm/main.h>

namespace shelly::services {

  namespace {
    constexpr log::Domain kLog{"lockscreen"};
  } // namespace

  LockService::LockService(config::Store& config) : config_(config) {}

  LockService::~LockService() { pending_idle_.disconnect(); }

  void LockService::set_supported(bool supported) {
    if (supported != supported_) {
      supported_ = supported;
      signal_changed_.emit();
    }
  }

  bool LockService::enabled() const { return config_.snapshot().get_bool("lockscreen.enabled"); }

  bool LockService::lock_before_suspend() const {
    return enabled() && config_.snapshot().get_bool("lockscreen.lock_before_suspend");
  }

  std::optional<std::string> LockService::unavailable_reason() const {
    if (!enabled()) {
      return "The lock screen is turned off";
    }
    if (!supported_ || !locker_) {
      return "This compositor cannot lock the screen (it lacks ext-session-lock-v1)";
    }
    return std::nullopt;
  }

  std::optional<std::string> LockService::lock() {
    if (active()) {
      return std::nullopt;
    }
    if (std::optional<std::string> reason = unavailable_reason()) {
      return reason;
    }
    return locker_(screens_off_);
  }

  void LockService::lock_then(std::function<void()> then) {
    then_ = std::move(then);
    if (state_ == State::Locked && shown_) {
      run_pending();
      return;
    }
    if (active()) {
      return; // Runs once the lock is shown.
    }
    if (const std::optional<std::string> reason = lock()) {
      kLog.warning("cannot lock first: {}; nothing more happens", *reason);
      then_ = nullptr;
    }
  }

  void LockService::set_state(State state) {
    if (state == state_) {
      return;
    }
    state_ = state;
    if (state_ != State::Locked) {
      shown_ = false;
    }
    if (state_ == State::Unlocked || state_ == State::Unlocking) {
      then_ = nullptr; // The lock ended before it was shown, or is ending.
      pending_idle_.disconnect();
    }
    signal_changed_.emit();
  }

  void LockService::set_shown(bool shown) {
    if (shown == shown_ || (shown && state_ != State::Locked)) {
      return;
    }
    shown_ = shown;
    signal_changed_.emit();
    if (shown_ && then_) {
      run_pending();
    }
  }

  // From the main loop, never from inside the caller.
  void LockService::run_pending() {
    pending_idle_.disconnect();
    pending_idle_ = Glib::signal_idle().connect([this] {
      if (then_ && state_ == State::Locked) {
        std::function<void()> then = std::move(then_);
        then_ = nullptr;
        then();
      }
      return false;
    });
  }

} // namespace shelly::services
