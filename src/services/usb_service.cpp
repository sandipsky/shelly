#include "services/usb_service.hpp"

#include "core/log.hpp"

#include <cstring>
#include <glib.h>
#include <glibmm/main.h>
#include <libudev.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"usb"};

    sound::Ms now_ms() { return g_get_monotonic_time() / 1000; }

    std::string text(const char* value) { return value != nullptr ? value : ""; }

    // Whole devices only, not their interfaces.
    bool is_device(udev_device* device) {
      const char* type = udev_device_get_devtype(device);
      return type != nullptr && std::strcmp(type, "usb_device") == 0;
    }

    sound::UsbDevice describe(udev_device* device) {
      return {
          text(udev_device_get_syspath(device)),
          text(udev_device_get_sysname(device)),
          // The kernel's word on the port: "removable", "fixed" or "unknown".
          text(udev_device_get_sysattr_value(device, "removable")),
      };
    }

  } // namespace

  UsbService::~UsbService() { set_active(false); }

  void UsbService::set_active(bool active) {
    if (active == (udev_ != nullptr)) {
      return;
    }
    if (!active) {
      monitor_source_.disconnect();
      if (monitor_ != nullptr) {
        udev_monitor_unref(monitor_);
        monitor_ = nullptr;
      }
      udev_unref(udev_);
      udev_ = nullptr;
      gate_ = {};
      return;
    }

    udev_ = udev_new();
    if (udev_ == nullptr) {
      kLog.warning_once("udev", "udev is not available; USB devices make no sound");
      return;
    }
    // The monitor first, so nothing plugged in while the list is read is missed.
    monitor_ = udev_monitor_new_from_netlink(udev_, "udev");
    if (monitor_ != nullptr) {
      udev_monitor_filter_add_match_subsystem_devtype(monitor_, "usb", "usb_device");
      if (udev_monitor_enable_receiving(monitor_) == 0) {
        monitor_source_ = Glib::signal_io().connect(
            [this](Glib::IOCondition) { return on_monitor(); }, udev_monitor_get_fd(monitor_), Glib::IOCondition::IO_IN
        );
      } else {
        kLog.warning_once("monitor", "no udev events; USB devices make no sound");
      }
    }

    // What is plugged in already makes no sound now, but does when it is pulled out.
    udev_enumerate* enumerate = udev_enumerate_new(udev_);
    udev_enumerate_add_match_subsystem(enumerate, "usb");
    udev_enumerate_add_match_property(enumerate, "DEVTYPE", "usb_device");
    udev_enumerate_scan_devices(enumerate);
    udev_list_entry* entry = nullptr;
    int present = 0;
    udev_list_entry_foreach(entry, udev_enumerate_get_list_entry(enumerate)) {
      if (udev_device* device = udev_device_new_from_syspath(udev_, udev_list_entry_get_name(entry))) {
        const sound::UsbDevice found = describe(device);
        if (sound::counts(found)) {
          ++present;
        }
        gate_.present(found);
        udev_device_unref(device);
      }
    }
    udev_enumerate_unref(enumerate);
    kLog.debug("watching USB devices; {} plugged in now", present);
  }

  void UsbService::set_sleeping(bool asleep) { gate_.sleeping(asleep, now_ms()); }

  bool UsbService::on_monitor() {
    udev_device* device = udev_monitor_receive_device(monitor_);
    if (device == nullptr) {
      return true;
    }
    const char* action = udev_device_get_action(device);
    sound::UsbGate::Heard heard = sound::UsbGate::Heard::Nothing;
    if (action != nullptr && is_device(device)) {
      const sound::UsbDevice found = describe(device);
      if (std::strcmp(action, "add") == 0) {
        heard = gate_.added(found, now_ms());
        kLog.debug(
            "{} plugged in ({}){}", found.sysname, found.removable.empty() ? "unknown" : found.removable,
            heard == sound::UsbGate::Heard::Inserted ? "" : "; not heard"
        );
      } else if (std::strcmp(action, "remove") == 0) {
        heard = gate_.removed(found.syspath, now_ms());
        kLog.debug("{} pulled out{}", found.sysname, heard == sound::UsbGate::Heard::Removed ? "" : "; not heard");
      }
    }
    udev_device_unref(device);
    if (heard != sound::UsbGate::Heard::Nothing) {
      signal_plug_.emit(heard == sound::UsbGate::Heard::Inserted);
    }
    return true;
  }

} // namespace shelly::services
