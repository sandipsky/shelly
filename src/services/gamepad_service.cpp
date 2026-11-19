#include "services/gamepad_service.hpp"

#include "core/gamepad.hpp"
#include "core/log.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <glib.h>
#include <glibmm/main.h>
#include <libevdev/libevdev.h>
#include <libudev.h>
#include <string_view>
#include <unistd.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"gamepad"};

    // After counting input from a device, it is read again this much later.
    constexpr unsigned kQuietMs = 1000;

    std::int64_t now_ms() { return g_get_monotonic_time() / 1000; }

    bool property_is(udev_device* device, const char* name, std::string_view value) {
      const char* found = udev_device_get_property_value(device, name);
      return found != nullptr && value == found;
    }

  } // namespace

  struct GamepadService::Device {
    std::string node;
    int fd = -1;
    libevdev* evdev = nullptr;
    gamepad::Filter filter;
    sigc::connection watch;
    sigc::connection resume;

    ~Device() {
      watch.disconnect();
      resume.disconnect();
      if (evdev != nullptr) {
        libevdev_free(evdev);
      }
      if (fd >= 0) {
        ::close(fd);
      }
    }
  };

  GamepadService::GamepadService() = default;

  GamepadService::~GamepadService() { stop(); }

  void GamepadService::set_active(bool active) {
    if (active == (udev_ != nullptr)) {
      return;
    }
    if (active) {
      start();
    } else {
      stop();
    }
  }

  void GamepadService::start() {
    udev_ = udev_new();
    if (udev_ == nullptr) {
      kLog.warning_once("udev", "udev is not available; controller input does not count as activity (PWR-24)");
      return;
    }
    // Hot-plug. Without the monitor (some containers) the controllers present now still count.
    monitor_ = udev_monitor_new_from_netlink(udev_, "udev");
    if (monitor_ != nullptr) {
      udev_monitor_filter_add_match_subsystem_devtype(monitor_, "input", nullptr);
      if (udev_monitor_enable_receiving(monitor_) == 0) {
        monitor_watch_ = Glib::signal_io().connect(
            [this](Glib::IOCondition) { return on_monitor(); }, udev_monitor_get_fd(monitor_), Glib::IOCondition::IO_IN
        );
      } else {
        kLog.debug("no udev events: controllers plugged in later are not seen");
      }
    }

    udev_enumerate* enumerate = udev_enumerate_new(udev_);
    udev_enumerate_add_match_subsystem(enumerate, "input");
    udev_enumerate_add_match_property(enumerate, "ID_INPUT_JOYSTICK", "1");
    udev_enumerate_scan_devices(enumerate);
    udev_list_entry* entry = nullptr;
    udev_list_entry_foreach(entry, udev_enumerate_get_list_entry(enumerate)) {
      if (udev_device* device = udev_device_new_from_syspath(udev_, udev_list_entry_get_name(entry))) {
        add(device);
        udev_device_unref(device);
      }
    }
    udev_enumerate_unref(enumerate);
    kLog.debug("watching {} game controller node(s)", devices_.size());
  }

  void GamepadService::stop() {
    monitor_watch_.disconnect();
    devices_.clear();
    if (monitor_ != nullptr) {
      udev_monitor_unref(monitor_);
      monitor_ = nullptr;
    }
    if (udev_ != nullptr) {
      udev_unref(udev_);
      udev_ = nullptr;
    }
  }

  void GamepadService::add(udev_device* device) {
    const char* node = udev_device_get_devnode(device);
    // PWR-21: joystick-class event nodes; PWR-22: never a motion sensor.
    if (node == nullptr
        || !std::string_view{node}.starts_with("/dev/input/event")
        || !property_is(device, "ID_INPUT_JOYSTICK", "1")
        || property_is(device, "ID_INPUT_ACCELEROMETER", "1")) {
      return;
    }
    if (std::ranges::any_of(devices_, [node](const std::unique_ptr<Device>& known) { return known->node == node; })) {
      return;
    }
    const int fd = ::open(node, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
      const int error = errno;
      if (error == EACCES || error == EPERM) {
        // PWR-24: once, then on without this device.
        kLog.warning_once(
            "permission",
            std::string{"cannot read the game controller "}
                + node
                + " ("
                + std::strerror(error)
                + "); controller input does not count as activity"
        );
      } else {
        kLog.debug("cannot open {}: {}", node, std::strerror(error));
      }
      return;
    }
    auto entry = std::make_unique<Device>();
    entry->node = node;
    entry->fd = fd;
    if (libevdev_new_from_fd(fd, &entry->evdev) < 0) {
      kLog.debug("{} is not an evdev device", node);
      return;
    }
    if (libevdev_has_property(entry->evdev, INPUT_PROP_ACCELEROMETER) != 0) {
      return;
    }
    for (unsigned code = 0; code <= ABS_MAX; ++code) {
      if (libevdev_has_event_code(entry->evdev, EV_ABS, code) == 0) {
        continue;
      }
      if (const input_absinfo* info = libevdev_get_abs_info(entry->evdev, code)) {
        entry->filter.add_axis(
            code,
            gamepad::Axis{.minimum = info->minimum, .maximum = info->maximum, .flat = info->flat, .value = info->value}
        );
      }
    }
    const char* name = libevdev_get_name(entry->evdev);
    kLog.info("game controller {}: {}", node, name != nullptr ? name : "unnamed");
    Device& added = *entry;
    devices_.push_back(std::move(entry));
    watch(added);
  }

  void GamepadService::remove(const std::string& node) {
    const std::size_t removed =
        std::erase_if(devices_, [&node](const std::unique_ptr<Device>& device) { return device->node == node; });
    if (removed > 0) {
      kLog.info("game controller {} removed", node);
    }
  }

  bool GamepadService::on_monitor() {
    udev_device* device = udev_monitor_receive_device(monitor_);
    if (device == nullptr) {
      return true;
    }
    const char* action = udev_device_get_action(device);
    const char* node = udev_device_get_devnode(device);
    if (action != nullptr && node != nullptr) {
      if (std::string_view{action} == "add") {
        add(device);
      } else if (std::string_view{action} == "remove") {
        remove(node);
      }
    }
    udev_device_unref(device);
    return true;
  }

  void GamepadService::watch(Device& device) {
    device.watch = Glib::signal_io().connect(
        [this, &device](Glib::IOCondition condition) { return on_readable(device, condition); }, device.fd,
        Glib::IOCondition::IO_IN | Glib::IOCondition::IO_HUP | Glib::IOCondition::IO_ERR
    );
  }

  bool GamepadService::on_readable(Device& device, Glib::IOCondition condition) {
    const bool hung_up = (condition & (Glib::IOCondition::IO_HUP | Glib::IOCondition::IO_ERR)) != Glib::IOCondition{};
    bool input = false;
    if (hung_up || !drain(device, input)) {
      remove(std::string{device.node}); // GLib keeps this source alive until it returns.
      return false;
    }
    if (!input) {
      return true;
    }
    // NFR-02: quiet for a second; what arrives meanwhile is read then.
    device.resume = Glib::signal_timeout().connect(
        [this, &device] {
          watch(device);
          return false;
        },
        kQuietMs
    );
    signal_input_.emit(now_ms());
    return false; // `device` may be gone now.
  }

  bool GamepadService::drain(Device& device, bool& input) {
    input_event event{};
    unsigned flags = LIBEVDEV_READ_FLAG_NORMAL;
    while (true) {
      const int status = libevdev_next_event(device.evdev, flags, &event);
      if (status == -EAGAIN) {
        if (flags == LIBEVDEV_READ_FLAG_SYNC) {
          flags = LIBEVDEV_READ_FLAG_NORMAL; // Caught up after a dropped batch.
          continue;
        }
        break;
      }
      if (status < 0) {
        return false; // Unplugged.
      }
      if (status == LIBEVDEV_READ_STATUS_SYNC) {
        flags = LIBEVDEV_READ_FLAG_SYNC;
      }
      if (device.filter.event(event.type, event.code, event.value)) {
        input = true;
      }
    }
    return true;
  }

} // namespace shelly::services
