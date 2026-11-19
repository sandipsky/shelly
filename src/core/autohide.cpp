#include "core/autohide.hpp"

#include <algorithm>

namespace shelly::autohide {

  Mode mode_from_config(std::string_view value) {
    if (value == "on") {
      return Mode::On;
    }
    if (value == "smart") {
      return Mode::Smart;
    }
    return Mode::Off;
  }

  // The reference's barAutoHideSurfaceInputRegion (src/shell/bar/bar.cpp).
  Rect trigger_strip(Side side, int width, int height) {
    width = std::max(width, 0);
    height = std::max(height, 0);
    const bool vertical = side == Side::Left || side == Side::Right;
    const int strip = std::min(kTriggerPx, vertical ? width : height);
    switch (side) {
    case Side::Top:
      return {0, 0, width, strip};
    case Side::Bottom:
      return {0, height - strip, width, strip};
    case Side::Left:
      return {0, 0, strip, height};
    case Side::Right:
      return {width - strip, 0, strip, height};
    }
    return {0, 0, width, strip};
  }

  void Machine::set_mode(Mode mode) {
    if (mode == mode_) {
      return;
    }
    mode_ = mode;
    reveal_at_.reset();
    debounce_holds_ = false;
    peek_until_.reset();
  }

  void Machine::set_active_workspace(const std::string& id, Ms now) {
    if (id.empty()) {
      return; // The output has no active workspace right now; remember the last one.
    }
    const bool switched = !last_workspace_.empty() && id != last_workspace_;
    last_workspace_ = id;
    if (switched && mode_ != Mode::Off) {
      // A bar on screen at the switch stays through the debounce (the reference skips
      // hiding while its debounce runs); a hidden one waits for its end to show.
      debounce_holds_ = (reveal_at_ && debounce_holds_) || shown();
      // The debounce starts again with every switch; a reveal already showing stays
      // until its own end or the next one's.
      reveal_at_ = now + kRevealDebounceMs;
    }
  }

  void Machine::tick(Ms now) {
    if (reveal_at_ && now >= *reveal_at_) {
      reveal_at_.reset();
      debounce_holds_ = false;
      peek_until_ = now + kPeekHoldMs;
    }
    if (peek_until_ && now >= *peek_until_) {
      peek_until_.reset();
    }
  }

  std::optional<Ms> Machine::deadline() const {
    if (reveal_at_ && peek_until_) {
      return std::min(*reveal_at_, *peek_until_);
    }
    return reveal_at_ ? reveal_at_ : peek_until_;
  }

  bool Machine::shown() const {
    if (mode_ == Mode::Off) {
      return true;
    }
    if (pointer_inside_ || panel_open_ || peek_until_.has_value() || (reveal_at_ && debounce_holds_)) {
      return true;
    }
    return mode_ == Mode::Smart && pinned_;
  }

} // namespace shelly::autohide
