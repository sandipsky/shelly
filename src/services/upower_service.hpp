#pragma once

#include "core/battery.hpp"
#include "services/dbus.hpp"

#include <map>
#include <memory>
#include <optional>
#include <sigc++/signal.h>
#include <string>

namespace shelly::services {

  // The system battery and the power source, from UPower (BAT-01 to BAT-05, PWR-13;
  // docs/parity/battery.md). Ported from the reference's src/dbus/upower/upower_service.cpp,
  // asynchronous throughout (NFR-01): every device is a proxy whose properties are cached
  // and kept current by UPower's own signals.
  //
  // The battery is UPower's display device while it is present, otherwise the first
  // system battery. UPower is the one daemon Shelly asks the bus to start, once, when it
  // is not running yet (D264). Peripheral batteries (a mouse) never count: a desktop shows the
  // mains plug (BAT-05).
  class UPowerService {
  public:
    UPowerService();
    ~UPowerService();
    UPowerService(const UPowerService&) = delete;
    UPowerService& operator=(const UPowerService&) = delete;

    // UPower is on the bus.
    [[nodiscard]] bool running() const;

    // Nothing on a machine without a battery, or while UPower is not running.
    [[nodiscard]] const std::optional<battery::Battery>& battery() const { return battery_; }
    // BAT-03 row 5, from the first system battery.
    [[nodiscard]] const std::optional<battery::Health>& health() const { return health_; }
    // The power source (PWR-13).
    [[nodiscard]] bool on_battery() const;
    // Whether on_battery() can be acted on yet (PWR-36): UPower has answered, or the bus
    // could not start it, which leaves the machine on mains power (PWR-14). False only
    // for the first moments after start.
    [[nodiscard]] bool settled() const { return settled_; }

    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    void start_once();
    void enumerate();
    void add_device(const std::string& path);
    void recompute();

    dbus::Proxy manager_;
    dbus::Proxy display_;
    std::map<std::string, std::unique_ptr<dbus::Proxy>> devices_; // Ordered by object path.
    std::optional<battery::Battery> battery_;
    std::optional<battery::Health> health_;
    bool on_battery_ = false;
    bool running_ = false;
    bool settled_ = false;
    bool start_asked_ = false;
    dbus::Lifetime lifetime_;
    sigc::signal<void()> signal_changed_;
  };

} // namespace shelly::services
