#pragma once

#include <cstdint>

// Turning scroll input into steps (DS-43), with the reference's thresholds
// (docs/parity/bar.md, "Scroll on bar widgets").
namespace shelly {

  // Collects scroll deltas and reports whole steps: +1 for down or right, -1 for up or
  // left, 0 for "not yet".
  //
  //   - A wheel notch is one step. A high-resolution wheel sends fractions of a notch,
  //     which add up until a whole notch has turned.
  //   - A touchpad sends many small distances for one swipe. kTouchpadUnitsPerStep of
  //     them make a step, and steps come no faster than one per kTouchpadStepIntervalMs;
  //     distance covered meanwhile is dropped, so a swipe steps deliberately instead of
  //     skipping ten workspaces.
  //   - One event never gives more than one step.
  //   - Reversing direction, or pausing for kGestureGapMs, starts afresh.
  //
  // Time is passed in, so the logic can be tested without waiting.
  class ScrollStepper {
  public:
    static constexpr double kTouchpadUnitsPerStep = 20.0; // A wheel notch is 15 of the same units.
    static constexpr std::int64_t kTouchpadStepIntervalMs = 80;
    static constexpr std::int64_t kGestureGapMs = 100;

    // A wheel event: `notches` is 1 or -1 for a detent, a fraction for a smooth wheel.
    constexpr int wheel(double notches, std::int64_t now_ms) { return add(notches, true, now_ms); }

    // A touchpad event: `distance` in surface units, as the compositor reports it.
    constexpr int touchpad(double distance, std::int64_t now_ms) {
      return add(distance / kTouchpadUnitsPerStep, false, now_ms);
    }

    // Forgets a partly collected step: when the pointer enters or leaves the widget.
    constexpr void reset() {
      pending_ = 0.0;
      direction_ = 0;
      stepped_ = false;
      has_event_ = false;
    }

  private:
    constexpr int add(double delta, bool counted_notch, std::int64_t now_ms) {
      if (has_event_ && now_ms - last_event_ms_ >= kGestureGapMs) {
        reset();
      }
      has_event_ = true;
      last_event_ms_ = now_ms;

      if ((delta > 0.0 && pending_ < 0.0) || (delta < 0.0 && pending_ > 0.0)) {
        pending_ = 0.0;
      }
      pending_ += delta;

      const int whole = static_cast<int>(pending_); // Truncates towards zero.
      pending_ -= whole;
      if (whole == 0) {
        return 0;
      }

      const int direction = whole > 0 ? 1 : -1;
      const bool first = !stepped_ || direction != direction_;
      if (!counted_notch && !first && now_ms - last_step_ms_ < kTouchpadStepIntervalMs) {
        pending_ = 0.0; // Too soon after the last step: this distance does not count.
        return 0;
      }
      stepped_ = true;
      direction_ = direction;
      last_step_ms_ = now_ms;
      return direction;
    }

    double pending_ = 0.0;
    int direction_ = 0;
    bool stepped_ = false;
    bool has_event_ = false;
    std::int64_t last_event_ms_ = 0;
    std::int64_t last_step_ms_ = 0;
  };

} // namespace shelly
