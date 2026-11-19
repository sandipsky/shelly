#include "core/gamepad.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <linux/input-event-codes.h>

namespace shelly::gamepad {

  namespace {

    // A hat moves in whole steps (-1, 0, 1): every step is input.
    constexpr int kHatRange = 2;

  } // namespace

  int dead_zone(const Axis& axis) {
    const int range = axis.maximum - axis.minimum;
    if (range <= kHatRange) {
      return 0;
    }
    const auto share = static_cast<int>(std::lround(range * kDeadZoneFraction));
    return std::max(share, axis.flat);
  }

  void Filter::add_axis(unsigned code, const Axis& axis) {
    axes_[code] = State{.dead_zone = dead_zone(axis), .reference = axis.value};
  }

  bool Filter::event(unsigned type, unsigned code, int value) {
    if (type == EV_KEY) {
      return true;
    }
    if (type != EV_ABS) {
      return false;
    }
    auto found = axes_.find(code);
    if (found == axes_.end()) {
      // An axis the device did not declare: take its first value as where it rests.
      axes_[code] = State{.dead_zone = 0, .reference = value};
      return false;
    }
    State& state = found->second;
    if (std::abs(value - state.reference) <= state.dead_zone) {
      return false;
    }
    state.reference = value;
    return true;
  }

} // namespace shelly::gamepad
