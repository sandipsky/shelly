// The command lists and the log-out chain follow Noctalia v5.5.0's
// src/shell/session/session_action_runner.cpp and src/compositors/compositor_platform.cpp.
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.

#include "services/session_service.hpp"

#include "core/log.hpp"

#include <cstdlib>
#include <giomm/subprocess.h>
#include <glib.h>
#include <glibmm/main.h>
#include <memory>
#include <vector>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"session"};

    constexpr const char* kLogind = "org.freedesktop.login1";
    constexpr const char* kLogindPath = "/org/freedesktop/login1";
    constexpr const char* kManager = "org.freedesktop.login1.Manager";

    // The reference waits this long for `uwsm check is-active`.
    constexpr unsigned int kUwsmProbeMs = 2000;

    using Command = std::vector<std::string>;

    // Used only when logind is not on the bus (docs/parity/session.md, point 2).
    const std::vector<Command>& fallback_commands(SessionAction action) {
      static const std::vector<Command> suspend = {
          {"systemctl", "suspend"},
          {"loginctl", "suspend"},
          {"pm-suspend"},
          {"zzz"},
          {"pkexec", "pm-suspend"},
          {"run0", "pm-suspend"},
          {"pkexec", "sh", "-c", "echo mem > /sys/power/state"},
          {"run0", "sh", "-c", "echo mem > /sys/power/state"},
          {"sudo", "-n", "pm-suspend"},
          {"sudo", "-n", "zzz"},
          {"sudo", "-n", "sh", "-c", "echo mem > /sys/power/state"},
      };
      static const std::vector<Command> reboot = {
          {"systemctl", "reboot"}, {"loginctl", "reboot"}, {"reboot"},         {"/sbin/reboot"},
          {"/usr/sbin/reboot"},    {"pkexec", "reboot"},   {"run0", "reboot"}, {"sudo", "-n", "reboot"},
      };
      static const std::vector<Command> shutdown = {
          {"systemctl", "poweroff"}, {"loginctl", "poweroff"}, {"poweroff"},         {"/sbin/poweroff"},
          {"/usr/sbin/poweroff"},    {"pkexec", "poweroff"},   {"run0", "poweroff"}, {"sudo", "-n", "poweroff"},
      };
      static const std::vector<Command> none;
      switch (action) {
      case SessionAction::Suspend:
        return suspend;
      case SessionAction::Reboot:
        return reboot;
      case SessionAction::Shutdown:
        return shutdown;
      case SessionAction::Lock:
      case SessionAction::Logout:
        break;
      }
      return none;
    }

    bool on_path(const std::string& program) {
      char* found = g_find_program_in_path(program.c_str());
      const bool exists = found != nullptr;
      g_free(found);
      return exists;
    }

    // Starts the first command whose program exists, detached (as the reference's
    // runAsync); its outcome is not watched. Returns false when none could start.
    bool launch_first_available(const std::vector<Command>& commands) {
      for (const Command& command : commands) {
        if (command.empty() || !on_path(command.front())) {
          continue;
        }
        std::vector<char*> argv;
        for (const std::string& word : command) {
          argv.push_back(const_cast<char*>(word.c_str()));
        }
        argv.push_back(nullptr);
        GError* error = nullptr;
        // Without G_SPAWN_DO_NOT_REAP_CHILD GLib reaps the child itself.
        if (g_spawn_async(nullptr, argv.data(), nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, &error) != 0) {
          kLog.info("started {}", command.front());
          return true;
        }
        kLog.warning("cannot start {}: {}", command.front(), error != nullptr ? error->message : "unknown error");
        g_clear_error(&error);
      }
      return false;
    }

    std::size_t index_of(SessionAction action) { return static_cast<std::size_t>(action); }

    const char* can_method(SessionAction action) {
      switch (action) {
      case SessionAction::Suspend:
        return "CanSuspend";
      case SessionAction::Reboot:
        return "CanReboot";
      case SessionAction::Shutdown:
        return "CanPowerOff";
      case SessionAction::Lock:
      case SessionAction::Logout:
        break;
      }
      return nullptr;
    }

  } // namespace

  std::string_view session_action_id(SessionAction action) {
    switch (action) {
    case SessionAction::Lock:
      return "lock";
    case SessionAction::Logout:
      return "logout";
    case SessionAction::Suspend:
      return "suspend";
    case SessionAction::Reboot:
      return "reboot";
    case SessionAction::Shutdown:
      return "shutdown";
    }
    return "";
  }

  std::optional<SessionAction> session_action_from_id(std::string_view id) {
    for (const SessionAction action : kSessionActions) {
      if (session_action_id(action) == id) {
        return action;
      }
    }
    return std::nullopt;
  }

  std::string_view session_action_label(SessionAction action) {
    switch (action) {
    case SessionAction::Lock:
      return "Lock";
    case SessionAction::Logout:
      return "Log out";
    case SessionAction::Suspend:
      return "Suspend";
    case SessionAction::Reboot:
      return "Reboot";
    case SessionAction::Shutdown:
      return "Shut down";
    }
    return "";
  }

  glyphs::Glyph session_action_glyph(SessionAction action) {
    switch (action) {
    case SessionAction::Lock:
      return glyphs::glyph("lock");
    case SessionAction::Logout:
      return glyphs::glyph("logout");
    case SessionAction::Suspend:
      return glyphs::glyph("player-pause");
    case SessionAction::Reboot:
      return glyphs::glyph("refresh");
    case SessionAction::Shutdown:
      return glyphs::glyph("power");
    }
    return glyphs::glyph("power");
  }

  SessionService::SessionService(compositor::Backend& compositor, LockService& lock)
      : compositor_(compositor), lock_(lock), logind_(G_BUS_TYPE_SYSTEM, kLogind, kLogindPath, kManager),
        alive_(std::make_shared<bool>(true)) {
    lock_.signal_changed().connect([this] { signal_changed_.emit(); });
    // ARCH-13: ask again whenever logind comes or goes.
    logind_.signal_changed().connect([this] {
      can_ = {};
      ask_logind();
      signal_changed_.emit();
    });
  }

  SessionService::~SessionService() { alive_.reset(); }

  std::optional<std::string> SessionService::unavailable_reason(SessionAction action) const {
    switch (action) {
    case SessionAction::Lock:
      return lock_.unavailable_reason(); // LOCK-20
    case SessionAction::Logout:
      return std::nullopt; // The login-session commands are the last resort everywhere.
    case SessionAction::Suspend:
    case SessionAction::Reboot:
    case SessionAction::Shutdown:
      break;
    }
    if (logind_.owned()) {
      const std::string& answer = can_[index_of(action)];
      if (answer == "na" || answer == "no") {
        return std::string{
            action == SessionAction::Suspend ? "This system cannot suspend" : "Not allowed on this system"
        };
      }
      return std::nullopt; // "yes", "challenge", or not known yet.
    }
    for (const Command& command : fallback_commands(action)) {
      if (!command.empty() && on_path(command.front())) {
        return std::nullopt;
      }
    }
    return std::string{"No way to do this was found on this system"};
  }

  bool SessionService::hidden(SessionAction action) const { return action == SessionAction::Lock && !lock_.enabled(); }

  void SessionService::refresh() { ask_logind(); }

  void SessionService::ask_logind() {
    if (!logind_.owned()) {
      return;
    }
    for (const SessionAction action : {SessionAction::Suspend, SessionAction::Reboot, SessionAction::Shutdown}) {
      logind_.call(can_method(action), nullptr, [this, action, alive = std::weak_ptr<bool>{alive_}](dbus::Reply reply) {
        if (alive.expired()) {
          return;
        }
        std::string answer;
        if (reply.ok() && reply.reply) {
          dbus::Variant value = dbus::own(g_variant_get_child_value(reply.reply.get(), 0));
          answer = dbus::as_string(value.get());
        }
        if (can_[index_of(action)] != answer) {
          can_[index_of(action)] = answer;
          signal_changed_.emit();
        }
      });
    }
  }

  void SessionService::run(SessionAction action) {
    // One line per action, as the reference logs it.
    const char* session = std::getenv("XDG_SESSION_ID");
    const char* user = std::getenv("USER");
    kLog.info(
        "{} (compositor {}, session {}, user {})", session_action_id(action), compositor_.name(),
        session != nullptr ? session : "-", user != nullptr ? user : "-"
    );
    if (const std::optional<std::string> reason = unavailable_reason(action)) {
      kLog.warning("{} is not available: {}", session_action_id(action), *reason);
      return;
    }
    switch (action) {
    case SessionAction::Lock:
      if (const std::optional<std::string> reason = lock_.lock()) {
        kLog.warning("cannot lock: {}", *reason);
      }
      return;
    case SessionAction::Logout:
      log_out();
      return;
    case SessionAction::Suspend:
      // PWR-12: lock first, and suspend once the lock shows. Already locked (the lock
      // screen's own button) is a plain suspend.
      if (lock_.lock_before_suspend() && !lock_.unavailable_reason() && !lock_.active()) {
        lock_.lock_then([this, alive = std::weak_ptr<bool>{alive_}] {
          if (!alive.expired()) {
            power_action(SessionAction::Suspend, "Suspend");
          }
        });
        return;
      }
      power_action(action, "Suspend");
      return;
    case SessionAction::Reboot:
      power_action(action, "Reboot");
      return;
    case SessionAction::Shutdown:
      power_action(action, "PowerOff");
      return;
    }
  }

  // logind with interactive = true, so a polkit agent the user runs can ask when policy
  // wants it (docs/parity/session.md, point 2). Without logind, the reference's commands.
  void SessionService::power_action(SessionAction action, const char* method) {
    if (!logind_.owned()) {
      if (!launch_first_available(fallback_commands(action))) {
        kLog.warning("{}: no supported command found", session_action_id(action));
      }
      return;
    }
    logind_.call(method, g_variant_new("(b)", TRUE), [method](dbus::Reply reply) {
      if (!reply.ok()) {
        kLog.warning("logind refused {}: {}", method, reply.error);
      }
    });
  }

  // uwsm first, when it runs the session; its probe is asynchronous with the reference's
  // 2 s limit (docs/parity/session.md, point 4).
  void SessionService::log_out() {
    if (!on_path("uwsm")) {
      log_out_natively();
      return;
    }
    Glib::RefPtr<Gio::Subprocess> probe;
    try {
      probe = Gio::Subprocess::create(
          {"uwsm", "check", "is-active", "compositor-only"},
          Gio::Subprocess::Flags::STDOUT_SILENCE | Gio::Subprocess::Flags::STDERR_SILENCE
      );
    } catch (const Glib::Error& error) {
      kLog.debug("uwsm check failed to start: {}", error.what());
      log_out_natively();
      return;
    }
    // Whichever comes first: the probe's answer or the time limit.
    auto settled = std::make_shared<bool>(false);
    auto timer = std::make_shared<sigc::connection>();
    *timer = Glib::signal_timeout().connect(
        [this, probe, settled, alive = std::weak_ptr<bool>{alive_}] {
          if (!*settled && !alive.expired()) {
            *settled = true;
            probe->force_exit();
            kLog.debug("uwsm check took too long");
            log_out_natively();
          }
          return false;
        },
        kUwsmProbeMs
    );
    probe->wait_check_async([this, probe, settled, timer,
                             alive = std::weak_ptr<bool>{alive_}](Glib::RefPtr<Gio::AsyncResult>& result) {
      bool active = false;
      try {
        probe->wait_check_finish(result); // Throws unless it exited with 0.
        active = true;
      } catch (const Glib::Error&) {
        active = false;
      }
      if (*settled || alive.expired()) {
        return;
      }
      *settled = true;
      timer->disconnect();
      if (active && launch_first_available({{"uwsm", "stop"}})) {
        return;
      }
      log_out_natively();
    });
  }

  // The compositor's own exit; when it fails or there is none, the login session is ended
  // instead, so that Log out never fails silently (docs/parity/session.md, point 4).
  void SessionService::log_out_natively() {
    if (!compositor_.capabilities().log_out) {
      end_login_session();
      return;
    }
    compositor_.log_out([this, alive = std::weak_ptr<bool>{alive_}](bool ok) {
      if (!ok && !alive.expired()) {
        end_login_session();
      }
    });
  }

  void SessionService::end_login_session() {
    const char* session = std::getenv("XDG_SESSION_ID");
    if (session != nullptr
        && session[0] != '\0'
        && launch_first_available({{"loginctl", "terminate-session", session}})) {
      return;
    }
    if (launch_first_available({{"systemctl", "--user", "stop", "graphical-session.target"}})) {
      return;
    }
    const char* user = std::getenv("USER");
    if (user != nullptr && user[0] != '\0' && launch_first_available({{"loginctl", "terminate-user", user}})) {
      return;
    }
    kLog.warning("log out: nothing could end the session");
  }

} // namespace shelly::services
