#pragma once

#include "services/dbus.hpp"

#include <memory>
#include <sigc++/signal.h>
#include <string>

namespace shelly::services {

  // This login session as logind sees it, for the lock screen (LOCK-07, LOCK-09, PWR-12;
  // docs/parity/session.md, "logind"; docs/parity/lockscreen.md):
  //
  //   - logind's Lock and Unlock requests for this session (`loginctl lock-session`), taken
  //     only from logind's own name: a GDBus proxy of a well-known name hears no one else.
  //   - The session's LockedHint, set while the lock screen is up.
  //   - PrepareForSleep, and a "delay" inhibitor for sleep that lets the shell lock before
  //     the machine sleeps. The inhibitor's file descriptor is close-on-exec, so a launched
  //     program cannot hold the sleep off.
  //
  // Everything is asynchronous and survives logind restarting (ARCH-13, NFR-04).
  class LoginSession {
  public:
    LoginSession();
    ~LoginSession();
    LoginSession(const LoginSession&) = delete;
    LoginSession& operator=(const LoginSession&) = delete;

    void set_locked_hint(bool locked);

    // Takes the sleep delay inhibitor if it is not held; drops it.
    void take_sleep_delay();
    void release_sleep_delay();
    [[nodiscard]] bool holds_sleep_delay() const { return inhibitor_ >= 0; }

    [[nodiscard]] sigc::signal<void()>& signal_lock() { return signal_lock_; }
    [[nodiscard]] sigc::signal<void()>& signal_unlock() { return signal_unlock_; }
    // True as the machine goes to sleep, false when it is back.
    [[nodiscard]] sigc::signal<void(bool)>& signal_prepare_for_sleep() { return signal_prepare_for_sleep_; }

  private:
    void find_session();
    void follow_session(const std::string& path);

    dbus::Proxy manager_;
    std::unique_ptr<dbus::Proxy> session_;
    std::string session_path_;
    bool locked_hint_ = false;
    bool want_inhibitor_ = false;
    bool inhibiting_ = false; // A request for the inhibitor is on its way.
    int inhibitor_ = -1;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
    sigc::signal<void()> signal_lock_;
    sigc::signal<void()> signal_unlock_;
    sigc::signal<void(bool)> signal_prepare_for_sleep_;
  };

} // namespace shelly::services
