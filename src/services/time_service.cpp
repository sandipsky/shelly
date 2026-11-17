#include "services/time_service.hpp"

#include <algorithm>
#include <cstdint>
#include <glib.h>
#include <glibmm/main.h>

namespace shelly::services {

  namespace {

    constexpr std::int64_t kMicrosecondsPerSecond = 1'000'000;
    constexpr std::int64_t kMicrosecondsPerMinute = 60 * kMicrosecondsPerSecond;

    // Milliseconds from now to the next whole second or minute of the wall clock,
    // rounded up, and never zero.
    unsigned int until_next_boundary(bool seconds) {
      const std::int64_t unit = seconds ? kMicrosecondsPerSecond : kMicrosecondsPerMinute;
      const std::int64_t now = g_get_real_time();
      const std::int64_t remaining = unit - now % unit;
      return static_cast<unsigned int>(std::max<std::int64_t>(1, (remaining + 999) / 1000));
    }

  } // namespace

  TimeService::Watch::Watch(TimeService& service, sigc::connection connection)
      : service_(service), connection_(std::move(connection)) {}

  TimeService::Watch::~Watch() {
    connection_.disconnect();
    if (needs_seconds_) {
      --service_.seconds_watchers_;
    }
    --service_.watchers_;
    service_.reschedule();
  }

  void TimeService::Watch::set_needs_seconds(bool needs_seconds) {
    if (needs_seconds_ == needs_seconds) {
      return;
    }
    needs_seconds_ = needs_seconds;
    service_.seconds_watchers_ += needs_seconds ? 1 : -1;
    service_.reschedule();
  }

  TimeService::~TimeService() { timer_.disconnect(); }

  std::unique_ptr<TimeService::Watch> TimeService::watch(sigc::slot<void()> on_tick) {
    ++watchers_;
    std::unique_ptr<Watch> handle{new Watch(*this, signal_tick_.connect(std::move(on_tick)))};
    reschedule();
    return handle;
  }

  void TimeService::reschedule() {
    timer_.disconnect();
    if (watchers_ <= 0) {
      return; // Nobody is looking at a clock: no wake-ups at all.
    }
    timer_ = Glib::signal_timeout().connect(
        sigc::mem_fun(*this, &TimeService::on_timeout), until_next_boundary(seconds_watchers_ > 0)
    );
  }

  bool TimeService::on_timeout() {
    signal_tick_.emit();
    // One-shot, re-armed for the following boundary: the delay differs every time, and a
    // tick that came late does not push the later ones back.
    reschedule();
    return false;
  }

} // namespace shelly::services
