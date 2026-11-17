#pragma once

#include <functional>
#include <glibmm/main.h>
#include <optional>
#include <sigc++/connection.h>

namespace shelly::ui {

  // Hands values on at most once per interval while they keep coming, and always hands on
  // the last one: for a slider that drives a device while it is dragged (a level, the
  // brightness). The first value goes out at once, so the device follows the pointer.
  // Destroying the throttle hands on a value still waiting.
  class Throttle {
  public:
    Throttle(unsigned int interval_ms, std::function<void(double)> write)
        : interval_ms_(interval_ms), write_(std::move(write)) {}

    ~Throttle() { flush(); }

    Throttle(const Throttle&) = delete;
    Throttle& operator=(const Throttle&) = delete;

    void push(double value) {
      if (!timer_.connected()) {
        write_(value);
        timer_ = Glib::signal_timeout().connect(
            [this] {
              if (!pending_) {
                return false; // Quiet for a whole interval: done.
              }
              const double next = *pending_;
              pending_.reset();
              write_(next);
              return true;
            },
            interval_ms_
        );
        return;
      }
      pending_ = value;
    }

    void flush() {
      timer_.disconnect();
      if (pending_) {
        const double last = *pending_;
        pending_.reset();
        write_(last);
      }
    }

  private:
    unsigned int interval_ms_;
    std::function<void(double)> write_;
    std::optional<double> pending_;
    sigc::connection timer_;
  };

} // namespace shelly::ui
