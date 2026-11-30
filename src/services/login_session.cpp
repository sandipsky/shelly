// Follows Noctalia v5.5.0's src/dbus/logind/logind_service.cpp (session lookup, Lock and
// Unlock, LockedHint, the sleep delay inhibitor). Copyright (c) 2026 noctalia-dev. MIT
// licence; see THIRD_PARTY_NOTICES.md.

#include "services/login_session.hpp"

#include "core/log.hpp"

#include <cstdlib>
#include <fcntl.h>
#include <gio/gunixfdlist.h>
#include <unistd.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"logind"};

    constexpr const char* kLogind = "org.freedesktop.login1";
    constexpr const char* kManagerPath = "/org/freedesktop/login1";
    constexpr const char* kManager = "org.freedesktop.login1.Manager";
    constexpr const char* kSession = "org.freedesktop.login1.Session";

    // REF-22: the inhibitors name Shelly, not the reference.
    constexpr const char* kWho = "Shelly";

  } // namespace

  LoginSession::LoginSession()
      : manager_(G_BUS_TYPE_SYSTEM, kLogind, kManagerPath, kManager), sleep_{"sleep", "Lock before sleep"},
        shutdown_{"shutdown", "Play the shutdown sound"} {
    manager_.signal_changed().connect([this] {
      if (manager_.owned()) {
        find_session();
        for (Delay* delay : {&sleep_, &shutdown_}) {
          if (delay->wanted && delay->fd < 0) {
            take(*delay);
          }
        }
      } else {
        session_.reset();
        session_path_.clear();
        // logind is gone and its descriptors with it. The lock screen takes the sleep delay
        // again at its own moments, as before; the shutdown delay stands for a setting
        // and is taken again when logind is back.
        release(sleep_);
        const bool shutdown_wanted = shutdown_.wanted;
        release(shutdown_);
        shutdown_.wanted = shutdown_wanted;
      }
    });
    manager_.signal_signal().connect([this](const std::string& name, GVariant* parameters) {
      if (name != "PrepareForSleep" && name != "PrepareForShutdown") {
        return;
      }
      gboolean starting = FALSE;
      g_variant_get(parameters, "(b)", &starting);
      if (name == "PrepareForSleep") {
        signal_prepare_for_sleep_.emit(starting != FALSE);
      } else {
        kLog.debug("logind: the machine {}", starting != FALSE ? "is shutting down" : "is not shutting down after all");
        signal_prepare_for_shutdown_.emit(starting != FALSE);
      }
    });
  }

  LoginSession::~LoginSession() {
    alive_.reset();
    for (const Delay* delay : {&sleep_, &shutdown_}) {
      if (delay->fd >= 0) {
        ::close(delay->fd);
      }
    }
  }

  // $XDG_SESSION_ID first, then the session this process belongs to.
  void LoginSession::find_session() {
    const char* id = std::getenv("XDG_SESSION_ID");
    const auto by_pid = [this] {
      manager_.call(
          "GetSessionByPID", g_variant_new("(u)", static_cast<guint32>(::getpid())),
          [this, alive = std::weak_ptr<bool>{alive_}](dbus::Reply reply) {
            if (alive.expired()) {
              return;
            }
            if (!reply.ok() || !reply.reply) {
              kLog.debug("no login session for this process: {}", reply.error);
              return;
            }
            dbus::Variant path = dbus::own(g_variant_get_child_value(reply.reply.get(), 0));
            follow_session(dbus::as_string(path.get()));
          }
      );
    };
    if (id == nullptr || id[0] == '\0') {
      by_pid();
      return;
    }
    manager_.call(
        "GetSession", g_variant_new("(s)", id), [this, by_pid, alive = std::weak_ptr<bool>{alive_}](dbus::Reply reply) {
          if (alive.expired()) {
            return;
          }
          if (!reply.ok() || !reply.reply) {
            by_pid();
            return;
          }
          dbus::Variant path = dbus::own(g_variant_get_child_value(reply.reply.get(), 0));
          follow_session(dbus::as_string(path.get()));
        }
    );
  }

  void LoginSession::follow_session(const std::string& path) {
    if (path.empty() || path == session_path_) {
      return;
    }
    kLog.debug("login session {}", path);
    session_path_ = path;
    session_ = std::make_unique<dbus::Proxy>(G_BUS_TYPE_SYSTEM, kLogind, path, kSession);
    session_->signal_signal().connect([this](const std::string& name, GVariant*) {
      if (name == "Lock") {
        kLog.info("logind asks to lock the session");
        signal_lock_.emit();
      } else if (name == "Unlock") {
        kLog.info("logind asks to unlock the session");
        signal_unlock_.emit();
      }
    });
    session_->signal_changed().connect([this] {
      if (session_ && session_->owned() && locked_hint_) {
        session_->call("SetLockedHint", g_variant_new("(b)", TRUE));
      }
    });
  }

  void LoginSession::set_locked_hint(bool locked) {
    locked_hint_ = locked;
    if (!session_ || !session_->owned()) {
      return;
    }
    session_->call("SetLockedHint", g_variant_new("(b)", locked ? TRUE : FALSE), [](dbus::Reply reply) {
      if (!reply.ok()) {
        kLog.debug("SetLockedHint: {}", reply.error);
      }
    });
  }

  void LoginSession::take_sleep_delay() { take(sleep_); }
  void LoginSession::release_sleep_delay() { release(sleep_); }
  void LoginSession::take_shutdown_delay() { take(shutdown_); }
  void LoginSession::release_shutdown_delay() { release(shutdown_); }

  void LoginSession::take(Delay& delay) {
    delay.wanted = true;
    if (delay.fd >= 0 || delay.asking || !manager_.owned()) {
      return;
    }
    delay.asking = true;
    struct Call {
      LoginSession* self;
      Delay* delay; // A member of `self`: valid while `alive` is.
      std::weak_ptr<bool> alive;
    };
    g_dbus_connection_call_with_unix_fd_list(
        manager_.connection(), kLogind, kManagerPath, kManager, "Inhibit",
        g_variant_new("(ssss)", delay.what, kWho, delay.why, "delay"), G_VARIANT_TYPE("(h)"), G_DBUS_CALL_FLAGS_NONE,
        -1, nullptr, nullptr,
        [](GObject* source, GAsyncResult* result, gpointer data) {
          std::unique_ptr<Call> call(static_cast<Call*>(data));
          GUnixFDList* fds = nullptr;
          GError* error = nullptr;
          GVariant* reply =
              g_dbus_connection_call_with_unix_fd_list_finish(G_DBUS_CONNECTION(source), &fds, result, &error);
          int fd = -1;
          if (reply != nullptr && fds != nullptr) {
            gint32 index = -1;
            g_variant_get(reply, "(h)", &index);
            fd = g_unix_fd_list_get(fds, index, nullptr);
          }
          if (reply != nullptr) {
            g_variant_unref(reply);
          }
          if (fds != nullptr) {
            g_object_unref(fds);
          }
          if (call->alive.expired()) {
            if (fd >= 0) {
              ::close(fd);
            }
            g_clear_error(&error);
            return;
          }
          Delay& taken = *call->delay;
          taken.asking = false;
          if (fd < 0) {
            kLog.warning("cannot delay {}: {}", taken.what, error != nullptr ? error->message : "no descriptor");
            g_clear_error(&error);
            return;
          }
          // A child that inherited it would hold the machine up for InhibitDelayMaxSec.
          ::fcntl(fd, F_SETFD, ::fcntl(fd, F_GETFD) | FD_CLOEXEC);
          if (!taken.wanted) {
            ::close(fd);
            return;
          }
          taken.fd = fd;
          kLog.debug("holding a {} delay inhibitor", taken.what);
        },
        new Call{this, &delay, alive_}
    );
  }

  void LoginSession::release(Delay& delay) {
    delay.wanted = false;
    if (delay.fd >= 0) {
      ::close(delay.fd);
      delay.fd = -1;
      kLog.debug("released the {} delay inhibitor", delay.what);
    }
  }

} // namespace shelly::services
