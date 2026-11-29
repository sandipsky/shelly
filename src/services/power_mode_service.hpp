#pragma once

#include "compositor/backend.hpp"
#include "core/config/store.hpp"
#include "core/power_mode.hpp"
#include "services/idle_service.hpp"
#include "services/power_profiles_service.hpp"
#include "services/upower_service.hpp"

#include <sigc++/connection.h>
#include <vector>

namespace shelly::services {

  // The refresh rate and power profile of each power source (§6.9, PWR-05 to PWR-08,
  // PWR-30 to PWR-38). The rules are power_mode::Machine's; this service feeds it and
  // carries out what it decides:
  //
  //   UPower                  the power source, once it is known (PWR-36)
  //   the compositor backend  the built-in display's modes, and switching one (ARCH-11);
  //                           temporary, as the Battery popup's row (BAT-03)
  //   power-profiles-daemon   the profiles on offer, and making one active
  //   the idle service        screens Shelly turned off, which hold the rate back (PWR-38)
  //
  // Nothing happens while every value is "Don't change", the default.
  class PowerModeService {
  public:
    struct Peers {
      config::Store& config;
      compositor::Backend& compositor;
      UPowerService& upower;
      PowerProfilesService& profiles;
      IdleService& idle;
    };

    explicit PowerModeService(Peers peers);
    ~PowerModeService();
    PowerModeService(const PowerModeService&) = delete;
    PowerModeService& operator=(const PowerModeService&) = delete;

  private:
    [[nodiscard]] power_mode::Settings settings() const;
    [[nodiscard]] power_mode::Source source() const;
    void apply(const power_mode::Effects& effects);

    Peers p_;
    power_mode::Machine machine_;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::services
