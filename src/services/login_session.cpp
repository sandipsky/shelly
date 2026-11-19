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

    // REF-22: the inhibitor names Shelly, not the reference.
    constexpr const char* kWho = "Shelly";
    constexpr const char* kWhy = "Lock before sleep";

  } // namespace

  LoginSession::LoginSession() : manager_(G_BUS_TYPE_SYSTEM, kLogind, kManagerPath, kManager) {
    manager_.signal_changed().connect([this] {
      if (manager_.owned()) {
        find_session();
        if (want_inhibitor_ && inhibitor_ < 0) {
          take_sleep_delay();
        }
      } else {
        session_.reset();
        session_path_.clear();
        release_sleep_delay();
      }
    });
    manager_.signal_signal().connect([this](const std::string& name, GVariant* parameters) {
      if (name != "PrepareForSleep") {
        return;
      }
      gboolean sleeping = FALSE;
      g_variant_get(parameters, "(b)", &sleeping);
      signal_prepare_for_sleep_.emit(sleeping != FALSE);
    });
  }

  LoginSession::~LoginSession() {
    alive_.reset();
    if (inhibitor_ >= 0) {
      ::close(inhibitor_);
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

  void LoginSession::take_sleep_delay() {
    want_inhibitor_ = true;
    if (inhibitor_ >= 0 || inhibiting_ || !manager_.owned()) {
      return;
    }
    inhibiting_ = true;
    struct Call {
      LoginSession* self;
      std::weak_ptr<bool> alive;
    };
    g_dbus_connection_call_with_unix_fd_list(
        manager_.connection(), kLogind, kManagerPath, kManager, "Inhibit",
        g_variant_new("(ssss)", "sleep", kWho, kWhy, "delay"), G_VARIANT_TYPE("(h)"), G_DBUS_CALL_FLAGS_NONE, -1,
        nullptr, nullptr,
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
          LoginSession* self = call->self;
          self->inhibiting_ = false;
          if (fd < 0) {
            kLog.warning("cannot delay sleep to lock first: {}", error != nullptr ? error->message : "no descriptor");
            g_clear_error(&error);
            return;
          }
          // A child that inherited it would hold the sleep off for InhibitDelayMaxSec.
          ::fcntl(fd, F_SETFD, ::fcntl(fd, F_GETFD) | FD_CLOEXEC);
          if (!self->want_inhibitor_) {
            ::close(fd);
            return;
          }
          self->inhibitor_ = fd;
          kLog.debug("holding a sleep delay inhibitor");
        },
        new Call{this, alive_}
    );
  }

  void LoginSession::release_sleep_delay() {
    want_inhibitor_ = false;
    if (inhibitor_ >= 0) {
      ::close(inhibitor_);
      inhibitor_ = -1;
      kLog.debug("released the sleep delay inhibitor");
    }
  }

} // namespace shelly::services
