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
  //   - PrepareForShutdown, and a "delay" inhibitor for shutdown that lets the shutdown
  //     sound play before the machine powers off or restarts (SND-14).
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
    [[nodiscard]] bool holds_sleep_delay() const { return sleep_.fd >= 0; }

    // The same for shutdown (SND-14). logind waits for it at most InhibitDelayMaxSec
    // (5 s by default), so it is taken only while there is something to do first.
    void take_shutdown_delay();
    void release_shutdown_delay();
    [[nodiscard]] bool holds_shutdown_delay() const { return shutdown_.fd >= 0; }

    [[nodiscard]] sigc::signal<void()>& signal_lock() { return signal_lock_; }
    [[nodiscard]] sigc::signal<void()>& signal_unlock() { return signal_unlock_; }
    // True as the machine goes to sleep, false when it is back.
    [[nodiscard]] sigc::signal<void(bool)>& signal_prepare_for_sleep() { return signal_prepare_for_sleep_; }
    // True as the machine is about to power off or restart, false when that was called off.
    [[nodiscard]] sigc::signal<void(bool)>& signal_prepare_for_shutdown() { return signal_prepare_for_shutdown_; }

  private:
    // One "delay" inhibitor of logind's.
    struct Delay {
      const char* what; // "sleep" or "shutdown"
      const char* why;
      bool wanted = false;
      bool asking = false; // A request for it is on its way.
      int fd = -1;
    };

    void find_session();
    void follow_session(const std::string& path);
    void take(Delay& delay);
    void release(Delay& delay);

    dbus::Proxy manager_;
    std::unique_ptr<dbus::Proxy> session_;
    std::string session_path_;
    bool locked_hint_ = false;
    Delay sleep_;
    Delay shutdown_;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
    sigc::signal<void()> signal_lock_;
    sigc::signal<void()> signal_unlock_;
    sigc::signal<void(bool)> signal_prepare_for_sleep_;
    sigc::signal<void(bool)> signal_prepare_for_shutdown_;
  };

} // namespace shelly::services
