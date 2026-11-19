#pragma once

#include "core/lock.hpp"
#include "services/dbus.hpp"

#include <functional>
#include <memory>
#include <sigc++/signal.h>
#include <string>
#include <vector>

namespace shelly {
  class SerialWorker;
}

namespace shelly::services {

  // Who is signed in, for the lock screen's Sign-in step (LOCK-05):
  //
  //   Photo  AccountsService's IconFile, then ~/.face, then nothing (the UI shows a glyph)
  //   Name   AccountsService's RealName, then the GECOS field up to its first comma, then
  //          the login name
  //
  // AccountsService is read through a proxy that never starts it (NFR-04) and followed
  // live. The passwd lookup (NSS may go to the network) and the photo's decoding run on a
  // worker (NFR-01).
  class AccountService {
  public:
    using Photo = std::shared_ptr<const lock::Image>;

    AccountService();
    ~AccountService();
    AccountService(const AccountService&) = delete;
    AccountService& operator=(const AccountService&) = delete;

    [[nodiscard]] const std::string& login_name() const { return login_; }
    [[nodiscard]] std::string display_name() const;

    // The photo, `size` pixels square (cropped to fill it), or null when there is none.
    // `done` runs on the main loop, and never after the service is gone.
    void photo(int size, std::function<void(Photo)> done);

    // The name or the photo may have changed.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    void follow_user(const std::string& path);
    [[nodiscard]] std::vector<std::string> photo_candidates() const;

    dbus::Proxy accounts_;
    std::unique_ptr<dbus::Proxy> user_;
    std::string login_;
    std::string gecos_name_;
    std::string home_;
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
    sigc::signal<void()> signal_changed_;
    std::unique_ptr<SerialWorker> worker_; // Last: its jobs finish before the rest goes.
  };

} // namespace shelly::services
