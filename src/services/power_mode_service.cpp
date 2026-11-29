#include "services/power_mode_service.hpp"

#include "core/log.hpp"

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"power-mode"};

    std::string_view source_name(power_mode::Source source) {
      switch (source) {
      case power_mode::Source::Battery:
        return "on battery";
      case power_mode::Source::Mains:
        return "plugged in";
      case power_mode::Source::Unknown:
        break;
      }
      return "power source unknown";
    }

  } // namespace

  PowerModeService::PowerModeService(Peers peers) : p_(peers) {
    for (const char* key :
         {"power.battery.refresh_rate", "power.battery.power_profile", "power.plugged_in.refresh_rate",
          "power.plugged_in.power_profile"}) {
      connections_.push_back(p_.config.connect(key, [this] { apply(machine_.configure(settings())); }));
    }
    const auto follow_panel = [this] { apply(machine_.set_panel(compositor::builtin_panel(p_.compositor.outputs()))); };
    const auto follow_profiles = [this] { apply(machine_.set_profiles(p_.profiles.profiles(), p_.profiles.active())); };
    const auto follow_source = [this] {
      const power_mode::Source before = machine_.source();
      const power_mode::Effects effects = machine_.set_source(source());
      if (machine_.source() != before) {
        kLog.debug("{}", source_name(machine_.source()));
      }
      apply(effects);
    };
    connections_.push_back(p_.compositor.signal_outputs_changed().connect(follow_panel));
    connections_.push_back(p_.profiles.signal_changed().connect(follow_profiles));
    connections_.push_back(p_.upower.signal_changed().connect(follow_source));
    connections_.push_back(p_.idle.signal_screens_changed().connect([this] {
      apply(machine_.set_screens_off(p_.idle.screens_off()));
    }));

    // The source goes last: by then the machine knows what there is to switch.
    apply(machine_.configure(settings()));
    apply(machine_.set_screens_off(p_.idle.screens_off()));
    follow_panel();
    follow_profiles();
    follow_source();
  }

  PowerModeService::~PowerModeService() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  power_mode::Settings PowerModeService::settings() const {
    const config::Snapshot& s = p_.config.snapshot();
    return {
        .battery =
            {static_cast<int>(s.get_int("power.battery.refresh_rate")), s.get_string("power.battery.power_profile")},
        .plugged_in = {
            static_cast<int>(s.get_int("power.plugged_in.refresh_rate")), s.get_string("power.plugged_in.power_profile")
        },
    };
  }

  // PWR-36: nothing is assumed before UPower has answered; a machine where it cannot be
  // reached is on mains power (PWR-14).
  power_mode::Source PowerModeService::source() const {
    if (!p_.upower.settled()) {
      return power_mode::Source::Unknown;
    }
    return p_.upower.on_battery() ? power_mode::Source::Battery : power_mode::Source::Mains;
  }

  void PowerModeService::apply(const power_mode::Effects& effects) {
    const std::string_view source = source_name(machine_.source());
    if (effects.mode) {
      // The machine only names a mode of the panel it holds.
      const power_mode::Panel& panel = *machine_.panel();
      kLog.info("{}: {} to {:.2f} Hz", source, panel.name, panel.modes[*effects.mode].refresh_mhz / 1000.0);
      p_.compositor.set_output_mode(panel.name, *effects.mode);
    }
    if (effects.rate_not_offered) {
      kLog.warning(
          "{}: the built-in display does not offer {} Hz at its resolution; the rate stays as it is", source,
          *effects.rate_not_offered
      );
    }
    if (!effects.profile.empty()) {
      kLog.info("{}: power profile {}", source, effects.profile);
      p_.profiles.set_active(effects.profile);
    }
    if (!effects.profile_not_offered.empty()) {
      kLog.warning(
          "{}: the power profile {} is not offered on this machine; the profile stays as it is", source,
          effects.profile_not_offered
      );
    }
  }

} // namespace shelly::services
