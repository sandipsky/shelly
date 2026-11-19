#pragma once

#include <cstdint>
#include <glibmm/iochannel.h>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>
#include <vector>

struct udev;
struct udev_device;
struct udev_monitor;

namespace shelly::services {

  // Game controller input, which compositors do not see (PWR-20 to PWR-24;
  // docs/parity/idle.md, point 12). New in Shelly: the reference has no such service.
  //
  //   - Every joystick-class event node (udev ID_INPUT_JOYSTICK), hot-plugged ones from a
  //     udev monitor; accelerometer nodes are left alone (PWR-22).
  //   - What counts as input is gamepad::Filter's: buttons, and axes beyond their dead zone.
  //   - Read on the main loop without blocking (NFR-01). After counting input from a
  //     device it looks at that device again a second later, so play costs at most one
  //     wake-up a second per controller (NFR-02).
  //   - A node it may not open is logged once and skipped (PWR-24).
  //
  // It watches only while set_active(true): while some idle timeout is set.
  class GamepadService {
  public:
    GamepadService();
    ~GamepadService();
    GamepadService(const GamepadService&) = delete;
    GamepadService& operator=(const GamepadService&) = delete;

    void set_active(bool active);
    [[nodiscard]] bool active() const { return udev_ != nullptr; }
    [[nodiscard]] std::size_t devices() const { return devices_.size(); }

    // Real controller input, with its monotonic time in milliseconds.
    [[nodiscard]] sigc::signal<void(std::int64_t)>& signal_input() { return signal_input_; }

  private:
    struct Device;

    void start();
    void stop();
    void add(udev_device* device);
    void remove(const std::string& node);
    bool on_monitor();
    void watch(Device& device);
    bool on_readable(Device& device, Glib::IOCondition condition);
    // Reads what is waiting, setting `input` when some of it was real input; false when
    // the device is gone.
    static bool drain(Device& device, bool& input);

    udev* udev_ = nullptr;
    udev_monitor* monitor_ = nullptr;
    sigc::connection monitor_watch_;
    std::vector<std::unique_ptr<Device>> devices_;
    sigc::signal<void(std::int64_t)> signal_input_;
  };

} // namespace shelly::services
