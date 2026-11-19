#pragma once

#include "compositor/backend.hpp"
#include "core/glyphs.hpp"
#include "services/dbus.hpp"
#include "services/lock_service.hpp"

#include <array>
#include <optional>
#include <sigc++/signal.h>
#include <string>
#include <string_view>

namespace shelly::services {

  // SES-01: the five actions, as config.toml names them.
  enum class SessionAction { Lock, Logout, Suspend, Reboot, Shutdown };

  inline constexpr std::array<SessionAction, 5> kSessionActions = {
      SessionAction::Lock,   SessionAction::Logout,   SessionAction::Suspend,
      SessionAction::Reboot, SessionAction::Shutdown,
  };

  [[nodiscard]] std::string_view session_action_id(SessionAction action);
  [[nodiscard]] std::optional<SessionAction> session_action_from_id(std::string_view id);
  // "Lock", "Log out", ... (SES-01).
  [[nodiscard]] std::string_view session_action_label(SessionAction action);
  // The reference's glyph for each (src/shell/session/session_action_meta.cpp), the same
  // in the panel and in Settings (DS-32).
  [[nodiscard]] glyphs::Glyph session_action_glyph(SessionAction action);

  // Ends or suspends the session (SES-06; docs/parity/session.md). Widgets and panels call
  // it, never logind or the compositor (ARCH-10).
  //
  //   Suspend, Reboot, Shut down  logind's Suspend, Reboot, PowerOff (interactive), over
  //                               D-Bus and without blocking. Without logind on the bus,
  //                               the first of the reference's commands found on PATH.
  //   Log out                     `uwsm stop` when uwsm runs the session; else the
  //                               compositor's own exit; failing that, the reference's
  //                               login-session commands.
  //   Lock                        The lock screen, through LockService (LOCK-09).
  //
  // Suspend locks first, and suspends once the lock shows on every output, while
  // [lockscreen] enabled and lock_before_suspend are on and locking works (PWR-12;
  // docs/parity/session.md, point 1).
  //
  // Whether logind allows an action is asked (CanSuspend, ...) when logind appears and on
  // refresh(); "na" and "no" make the action unavailable (NFR-04).
  class SessionService {
  public:
    SessionService(compositor::Backend& compositor, LockService& lock);
    ~SessionService();
    SessionService(const SessionService&) = delete;
    SessionService& operator=(const SessionService&) = delete;

    // Why `action` cannot run on this system, or nothing when it can.
    [[nodiscard]] std::optional<std::string> unavailable_reason(SessionAction action) const;
    // Whether `action` is left out of the panel altogether: Lock while the lock screen is
    // off (docs/parity/session.md, point 5).
    [[nodiscard]] bool hidden(SessionAction action) const;

    // Asks logind again what it allows, for a panel that is opening.
    void refresh();

    // Runs `action` at once; there is no confirmation (SES-06). Failures are logged.
    void run(SessionAction action);

    // What unavailable_reason() says may have changed.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    void ask_logind();
    void power_action(SessionAction action, const char* method);
    void log_out();
    void log_out_natively();
    void end_login_session();

    compositor::Backend& compositor_;
    LockService& lock_;
    dbus::Proxy logind_;
    // logind's answers to CanSuspend, CanReboot, CanPowerOff: "yes", "no", "na",
    // "challenge"; empty while unknown.
    std::array<std::string, 5> can_{};
    std::shared_ptr<bool> alive_;
    sigc::signal<void()> signal_changed_;
  };

} // namespace shelly::services
