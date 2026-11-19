#pragma once

#include "services/dbus.hpp"

#include <functional>
#include <memory>
#include <sigc++/connection.h>
#include <string>
#include <string_view>

namespace shelly::services {

  // Unlocking with a fingerprint through fprintd, alongside the password (LOCK-07,
  // [lockscreen] fingerprint; docs/parity/lockscreen.md, "Fingerprint"). Ported from the
  // reference's FingerprintAuthenticator onto Shelly's asynchronous D-Bus layer:
  //
  //   GetDefaultDevice → Claim("") → VerifyStart("any") → VerifyStatus signals
  //
  // A match calls the authenticated callback. "No match" and fprintd's unknown error arm
  // it again after 250 ms, at most three times. fprintd is left alone while the machine
  // sleeps, and verification starts again after it. Without fprintd or a reader nothing
  // happens and nothing is said. Signals are taken from fprintd's own name only.
  class FingerprintService {
  public:
    using Status = std::function<void(const std::string& message, bool error)>;

    FingerprintService() = default;
    ~FingerprintService();
    FingerprintService(const FingerprintService&) = delete;
    FingerprintService& operator=(const FingerprintService&) = delete;

    void set_authenticated(std::function<void()> callback) { authenticated_ = std::move(callback); }
    // A message for the status line; empty takes the last one away.
    void set_status(Status callback) { status_ = std::move(callback); }

    void start();
    void stop();
    // logind's PrepareForSleep.
    void set_sleeping(bool sleeping);

  private:
    void verify(bool retry);
    void claim();
    void stop_verify();
    void release();
    void on_status(const std::string& result, bool done);
    void say(std::string_view message, bool error);
    void retry_later(bool count);

    GDBusConnection* bus_ = nullptr;
    std::string device_; // The reader's object path; empty until found.
    guint status_signal_ = 0;
    guint properties_signal_ = 0;
    dbus::Lifetime lifetime_;
    std::function<void()> authenticated_;
    Status status_;
    sigc::connection retry_;
    bool active_ = false;
    bool finding_ = false;
    bool claiming_ = false;
    bool claimed_ = false;
    bool sleeping_ = false;
    bool abort_ = false;
    bool reclaimed_ = false;
    int retries_ = 0;
  };

} // namespace shelly::services
