#pragma once

#include "core/osd.hpp"

#include <filesystem>
#include <memory>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>
#include <vector>

using GMainContext = struct _GMainContext;

namespace shelly {
  class SerialWorker;
}

namespace shelly::services {

  // Caps, Num and Scroll Lock, for the lock-keys OSD (OSD-02; docs/parity/osd.md,
  // "Triggers"). Ported from the reference's src/system/lock_keys_service.cpp: the
  // keyboard LEDs in sysfs (/sys/class/leds/*::capslock and the like), a key being on
  // when any of its LEDs is lit.
  //
  // The reference reads them every 200 ms; NFR-02 allows once a second, so that is the
  // rate (docs/parity/osd.md, point 4). Reads run on a worker (NFR-01), and only while
  // something listens: set_active(false) stops the timer.
  class LockKeysService {
  public:
    // `root` is normally "/sys"; tests point it at a fake tree.
    explicit LockKeysService(std::filesystem::path root = "/sys");
    ~LockKeysService();
    LockKeysService(const LockKeysService&) = delete;
    LockKeysService& operator=(const LockKeysService&) = delete;

    void set_active(bool active);

    // False until the first read, and when no keyboard LED exists.
    [[nodiscard]] bool available() const { return available_; }
    [[nodiscard]] const osd::LockState& state() const { return state_; }

    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

    // One read of the LEDs below `root`: nothing when there are none.
    [[nodiscard]] static std::optional<osd::LockState> read(const std::filesystem::path& root);

  private:
    void poll();

    std::filesystem::path root_;
    bool active_ = false;
    bool busy_ = false;
    bool available_ = false;
    osd::LockState state_;
    sigc::connection timer_;
    sigc::signal<void()> signal_changed_;
    GMainContext* context_;
    std::shared_ptr<bool> alive_;
    std::unique_ptr<SerialWorker> worker_;
  };

} // namespace shelly::services
