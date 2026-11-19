#pragma once

#include <map>

// What counts as real input from a game controller (PWR-20 to PWR-22;
// docs/parity/idle.md, point 12). Pure, so the noise rules are tested without a device
// (TEST-01); the gamepad service feeds it the evdev events it reads.
//
// Buttons count. An analogue axis counts once it has moved further than its dead zone
// from where it stood when it last counted (or when the device was opened): stick drift,
// trigger jitter and a controller lying on a desk stay inside it. A hat (a range of two
// steps or fewer) counts on any change.
namespace shelly::gamepad {

  // [ASSUMED] Cheap to change: the share of an axis's range that is noise.
  inline constexpr double kDeadZoneFraction = 0.10;

  // An absolute axis as the kernel describes it (struct input_absinfo).
  struct Axis {
    int minimum = 0;
    int maximum = 0;
    int flat = 0;  // The driver's own dead zone.
    int value = 0; // Where it stands now.
  };

  // How far `axis` must move to count: the larger of 10 % of its range and its `flat`;
  // 0 for a hat.
  [[nodiscard]] int dead_zone(const Axis& axis);

  class Filter {
  public:
    // Declares an absolute axis with its current position (EV_ABS `code`).
    void add_axis(unsigned code, const Axis& axis);

    // One evdev event (type, code, value as in struct input_event). True when it is real
    // input. EV_SYN, EV_MSC, force feedback and the like never count.
    bool event(unsigned type, unsigned code, int value);

  private:
    struct State {
      int dead_zone = 0;
      int reference = 0;
    };
    std::map<unsigned, State> axes_;
  };

} // namespace shelly::gamepad
