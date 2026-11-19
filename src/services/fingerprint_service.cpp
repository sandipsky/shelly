// Ported from Noctalia v5.5.0, src/auth/fingerprint_authenticator.cpp.
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.

#include "services/fingerprint_service.hpp"

#include "core/lock.hpp"
#include "core/log.hpp"

#include <glibmm/main.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"fingerprint"};

    constexpr const char* kFprint = "net.reactivated.Fprint";
    constexpr const char* kManagerPath = "/net/reactivated/Fprint/Manager";
    constexpr const char* kManager = "net.reactivated.Fprint.Manager";
    constexpr const char* kDevice = "net.reactivated.Fprint.Device";

    constexpr int kMostRetries = 3;
    constexpr unsigned kRetryDelayMs = 250;

    // A call whose answer nobody waits for, and which nothing cancels.
    void send(GDBusConnection* bus, const std::string& path, const char* method) {
      g_dbus_connection_call(
          bus, kFprint, path.c_str(), kDevice, method, nullptr, nullptr, G_DBUS_CALL_FLAGS_NONE, -1, nullptr, nullptr,
          nullptr
      );
    }

  } // namespace

  FingerprintService::~FingerprintService() {
    retry_.disconnect();
    release();
    if (bus_ != nullptr) {
      g_object_unref(bus_);
    }
  }

  void FingerprintService::start() {
    if (active_) {
      return;
    }
    active_ = true;
    abort_ = false;
    retries_ = 0;
    reclaimed_ = false;
    if (!sleeping_) {
      verify(false);
    }
  }

  void FingerprintService::stop() {
    retry_.disconnect();
    active_ = false;
    // Released even after "disconnected": fprintd reports a hot sensor that way too and
    // keeps the claim otherwise.
    release();
  }

  void FingerprintService::set_sleeping(bool sleeping) {
    sleeping_ = sleeping;
    if (sleeping) {
      // fprintd handles sleep itself and has powered the sensor down; a call now might
      // never be answered. Only the plan to re-arm is dropped.
      retry_.disconnect();
    } else if (active_ && !abort_) {
      verify(false);
    }
  }

  void FingerprintService::say(std::string_view message, bool error) {
    if (status_) {
      status_(std::string{message}, error);
    }
  }

  void FingerprintService::retry_later(bool count) {
    retry_.disconnect();
    retry_ = Glib::signal_timeout().connect(
        [this, count] {
          verify(count);
          return false;
        },
        kRetryDelayMs
    );
  }

  void FingerprintService::verify(bool retry) {
    if (!active_ || sleeping_ || abort_) {
      return;
    }
    if (bus_ == nullptr) {
      // Long open by now: the other system services share this connection.
      bus_ = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, nullptr);
      if (bus_ == nullptr) {
        return;
      }
    }
    if (device_.empty()) {
      if (finding_) {
        return;
      }
      finding_ = true;
      dbus::call(
          bus_, kFprint, kManagerPath, kManager, "GetDefaultDevice", nullptr, lifetime_, [this](dbus::Reply reply) {
            finding_ = false;
            if (!reply.ok() || !reply.reply) {
              kLog.info("no fingerprint reader: {}", reply.error);
              return;
            }
            dbus::Variant path = dbus::own(g_variant_get_child_value(reply.reply.get(), 0));
            device_ = dbus::as_string(path.get());
            if (device_.empty() || !active_) {
              device_.clear();
              return;
            }
            kLog.info("using fingerprint reader {}", device_);
            status_signal_ = g_dbus_connection_signal_subscribe(
                bus_, kFprint, kDevice, "VerifyStatus", device_.c_str(), nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
                [](GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar*, GVariant* parameters,
                   gpointer data) {
                  const gchar* result = nullptr;
                  gboolean done = FALSE;
                  g_variant_get(parameters, "(&sb)", &result, &done);
                  static_cast<FingerprintService*>(data)->on_status(result != nullptr ? result : "", done != FALSE);
                },
                this, nullptr
            );
            properties_signal_ = g_dbus_connection_signal_subscribe(
                bus_, kFprint, "org.freedesktop.DBus.Properties", "PropertiesChanged", device_.c_str(), kDevice,
                G_DBUS_SIGNAL_FLAGS_NONE,
                [](GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar*, GVariant* parameters,
                   gpointer data) {
                  dbus::Variant changed = dbus::own(g_variant_get_child_value(parameters, 1));
                  dbus::Variant present = dbus::lookup(changed.get(), "finger-present");
                  if (present && dbus::as_bool(present.get())) {
                    static_cast<FingerprintService*>(data)->say(lock::kFingerPresent, false);
                  }
                },
                this, nullptr
            );
            say(lock::kFingerReady, false);
            claim();
          }
      );
      return;
    }
    if (claiming_ || !claimed_) {
      return;
    }
    dbus::call(
        bus_, kFprint, device_.c_str(), kDevice, "VerifyStart", g_variant_new("(s)", "any"), lifetime_,
        [this, retry](dbus::Reply reply) {
          if (!active_) {
            return;
          }
          if (!reply.ok()) {
            kLog.info("cannot start fingerprint verification: {}", reply.error);
            // A claim lost over suspend and resume: find and claim the reader again, once.
            if (!reclaimed_
                && active_
                && !sleeping_
                && !abort_
                && reply.error_name == "net.reactivated.Fprint.Error.ClaimDevice") {
              reclaimed_ = true;
              release();
              retry_later(false);
              return;
            }
            say("", false);
            return;
          }
          kLog.debug("fingerprint verification started");
          reclaimed_ = false;
          if (retry) {
            ++retries_;
          }
          say(lock::kFingerReady, false);
        }
    );
  }

  void FingerprintService::claim() {
    if (device_.empty() || claiming_) {
      return;
    }
    claiming_ = true;
    dbus::call(
        bus_, kFprint, device_.c_str(), kDevice, "Claim", g_variant_new("(s)", ""), lifetime_,
        [this](dbus::Reply reply) {
          claiming_ = false;
          if (!reply.ok()) {
            kLog.info("cannot claim the fingerprint reader: {}", reply.error);
            return;
          }
          claimed_ = true;
          if (active_ && !sleeping_) {
            verify(false);
          } else if (!active_) {
            release();
          }
        }
    );
  }

  void FingerprintService::stop_verify() {
    retry_.disconnect();
    if (!device_.empty() && claimed_) {
      send(bus_, device_, "VerifyStop");
    }
  }

  void FingerprintService::release() {
    if (device_.empty()) {
      return;
    }
    if (claimed_) {
      send(bus_, device_, "VerifyStop");
      send(bus_, device_, "Release");
      kLog.info("released the fingerprint reader");
    }
    for (guint* id : {&status_signal_, &properties_signal_}) {
      if (*id != 0) {
        g_dbus_connection_signal_unsubscribe(bus_, *id);
        *id = 0;
      }
    }
    claimed_ = false;
    claiming_ = false;
    device_.clear();
  }

  void FingerprintService::on_status(const std::string& result, bool done) {
    if (!active_) {
      return;
    }
    if (sleeping_) {
      stop_verify();
      return;
    }
    kLog.debug("verify status {} (done {})", result, done);
    const lock::Verify verdict = lock::parse_verify(result);
    bool in_place = false;     // fprintd keeps verifying by itself.
    bool owns_restart = false; // This branch decides about the next round.
    switch (verdict) {
    case lock::Verify::Invalid:
      kLog.warning("unknown fingerprint status {}", result);
      break;
    case lock::Verify::Match:
      stop_verify();
      if (authenticated_) {
        authenticated_();
      }
      return;
    case lock::Verify::NoMatch:
    case lock::Verify::Error:
      stop_verify();
      owns_restart = true;
      if (retries_ >= kMostRetries) {
        say(lock::kFingerTooMany, true);
      } else {
        say(verdict == lock::Verify::NoMatch ? lock::kFingerNoMatch : lock::kFingerError, true);
        retry_later(true);
      }
      break;
    case lock::Verify::Retry:
      in_place = true;
      say(lock::kFingerRetry, false);
      break;
    case lock::Verify::SwipeTooShort:
      in_place = true;
      say(lock::kFingerSwipeTooShort, false);
      break;
    case lock::Verify::NotCentered:
      in_place = true;
      say(lock::kFingerNotCentered, false);
      break;
    case lock::Verify::RemoveAndRetry:
      in_place = true;
      say(lock::kFingerRemoveAndRetry, false);
      break;
    case lock::Verify::Disconnected:
      stop_verify();
      abort_ = true;
      say(lock::kFingerDisconnected, true);
      break;
    }
    // Otherwise verification starts again only when fprintd says this round is done.
    if (!in_place && !owns_restart && done && !abort_ && active_ && !sleeping_) {
      verify(true);
    }
  }

} // namespace shelly::services
