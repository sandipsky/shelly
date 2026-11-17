#pragma once

#include <memory>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <sigc++/slot.h>
#include <vector>

namespace shelly::services {

  // The clock tick (NFR-02): the one timer every clock on every bar shares.
  //
  // It wakes at the next boundary of the wall clock, not on a fixed interval: on the
  // minute while nobody needs seconds, on the second while somebody does. With no
  // watcher at all it does not wake.
  class TimeService {
  public:
    // A watcher's registration. Destroying it ends the watch.
    class Watch {
    public:
      ~Watch();
      Watch(const Watch&) = delete;
      Watch& operator=(const Watch&) = delete;

      // Whether this watcher needs a tick every second rather than every minute.
      void set_needs_seconds(bool needs_seconds);

    private:
      friend class TimeService;
      Watch(TimeService& service, sigc::connection connection);

      TimeService& service_;
      sigc::connection connection_;
      bool needs_seconds_ = false;
    };

    TimeService() = default;
    ~TimeService();
    TimeService(const TimeService&) = delete;
    TimeService& operator=(const TimeService&) = delete;

    // Calls `on_tick` at every boundary until the returned Watch is destroyed.
    [[nodiscard]] std::unique_ptr<Watch> watch(sigc::slot<void()> on_tick);

  private:
    void reschedule();
    bool on_timeout();

    sigc::signal<void()> signal_tick_;
    sigc::connection timer_;
    int watchers_ = 0;
    int seconds_watchers_ = 0;
  };

} // namespace shelly::services
