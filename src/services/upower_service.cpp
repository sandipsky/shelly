// Ported from the reference's src/dbus/upower/upower_service.cpp.
// Copyright (c) 2026 noctalia-dev, MIT licence (THIRD_PARTY_NOTICES.md).

#include "services/upower_service.hpp"

#include "core/log.hpp"

#include <algorithm>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"upower"};

    constexpr const char* kName = "org.freedesktop.UPower";
    constexpr const char* kPath = "/org/freedesktop/UPower";
    constexpr const char* kDisplayPath = "/org/freedesktop/UPower/devices/DisplayDevice";
    constexpr const char* kDevice = "org.freedesktop.UPower.Device";

    constexpr std::int64_t kTypeBattery = 2;

    battery::Battery read_battery(const dbus::Proxy& device) {
      battery::Battery out;
      out.percentage = device.get_double("Percentage");
      out.state = battery::state_from_upower(device.get_int("State"));
      out.seconds_to_empty = device.get_int("TimeToEmpty");
      out.seconds_to_full = device.get_int("TimeToFull");
      return battery::with_estimates(
          out,
          battery::Energy{device.get_double("Energy"), device.get_double("EnergyFull"), device.get_double("EnergyRate")}
      );
    }

    bool is_system_battery(const dbus::Proxy& device) {
      return device.owned()
          && device.get_int("Type") == kTypeBattery
          && device.get_bool("PowerSupply")
          && device.get_bool("IsPresent");
    }

  } // namespace

  UPowerService::UPowerService()
      : manager_(G_BUS_TYPE_SYSTEM, kName, kPath, kName), display_(G_BUS_TYPE_SYSTEM, kName, kDisplayPath, kDevice) {
    // UPower appearing, leaving or restarting (ARCH-13): the device list is read again.
    manager_.signal_changed().connect([this] { enumerate(); });
    manager_.signal_properties().connect([this](const std::vector<std::string>&) { recompute(); });
    manager_.signal_signal().connect([this](const std::string& signal, GVariant*) {
      if (signal == "DeviceAdded" || signal == "DeviceRemoved") {
        enumerate();
      }
    });
    display_.signal_changed().connect([this] { recompute(); });
    display_.signal_properties().connect([this](const std::vector<std::string>&) { recompute(); });
  }

  UPowerService::~UPowerService() = default;

  bool UPowerService::running() const { return running_; }

  bool UPowerService::on_battery() const { return on_battery_; }

  // UPower is activated over the bus and often not enabled as a unit, so right after boot
  // nothing may have started it yet. The bus is asked for it once (D264); a machine
  // without UPower answers with an error, which is a normal state (NFR-04).
  void UPowerService::start_once() {
    if (start_asked_ || manager_.connection() == nullptr) {
      return;
    }
    start_asked_ = true;
    dbus::call(
        manager_.connection(), "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
        "StartServiceByName", g_variant_new("(su)", kName, 0U), lifetime_, [this](dbus::Reply reply) {
          if (reply.ok()) {
            return; // Its name gets an owner next, and the devices are read.
          }
          kLog.debug("UPower was not started: {}", reply.error);
          // PWR-36: no UPower here, so the power source is settled: mains (PWR-14).
          if (!settled_) {
            settled_ = true;
            signal_changed_.emit();
          }
        }
    );
  }

  void UPowerService::enumerate() {
    if (!manager_.owned()) {
      start_once();
      devices_.clear();
      recompute();
      return;
    }
    manager_.call("EnumerateDevices", nullptr, [this](dbus::Reply reply) {
      if (!reply.ok()) {
        kLog.warning_once("enumerate", "cannot list UPower's devices: " + reply.error);
        return;
      }
      GVariant* paths = g_variant_get_child_value(reply.reply.get(), 0);
      std::vector<std::string> listed = dbus::as_strings(paths);
      g_variant_unref(paths);

      std::erase_if(devices_, [&listed](const auto& entry) {
        return std::ranges::find(listed, entry.first) == listed.end();
      });
      for (const std::string& path : listed) {
        if (!devices_.contains(path)) {
          add_device(path);
        }
      }
      recompute();
    });
  }

  void UPowerService::add_device(const std::string& path) {
    auto device = std::make_unique<dbus::Proxy>(G_BUS_TYPE_SYSTEM, kName, path, kDevice);
    device->signal_changed().connect([this] { recompute(); });
    device->signal_properties().connect([this](const std::vector<std::string>&) { recompute(); });
    devices_.emplace(path, std::move(device));
  }

  void UPowerService::recompute() {
    const bool running = manager_.owned();
    std::optional<battery::Battery> battery;
    std::optional<battery::Health> health;

    if (running) {
      // First the display device, UPower's combined view of the system batteries.
      if (display_.owned() && display_.get_bool("IsPresent") && display_.get_int("Type") == kTypeBattery) {
        battery = read_battery(display_);
      }
      // Then the first system battery by object path; health always comes from it.
      for (const auto& [path, device] : devices_) {
        if (!is_system_battery(*device)) {
          continue;
        }
        if (!battery) {
          battery = read_battery(*device);
        }
        health = battery::health(
            device->get_double("Capacity"), device->get_double("EnergyFull"), device->get_double("EnergyFullDesign")
        );
        break;
      }
    }

    const bool on_battery = running && manager_.get_bool("OnBattery");
    // Once UPower has answered the source is known; it stays so when UPower stops later,
    // which is never started again (D264).
    const bool settled = settled_ || running;
    if (running == running_
        && settled == settled_
        && battery == battery_
        && health == health_
        && on_battery == on_battery_) {
      return;
    }
    running_ = running;
    settled_ = settled;
    battery_ = battery;
    health_ = health;
    on_battery_ = on_battery;
    signal_changed_.emit();
  }

} // namespace shelly::services
