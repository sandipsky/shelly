#pragma once

#include "services/dbus.hpp"

#include <sigc++/signal.h>
#include <string>
#include <vector>

namespace shelly::services {

  // The power profile, from power-profiles-daemon (BAT-03 row 3; docs/parity/battery.md).
  // Ported from the reference's src/dbus/power/power_profiles_service.cpp.
  //
  // Only the name org.freedesktop.UPower.PowerProfiles is used, and the daemon is never
  // started: an installed but stopped daemon means "no power profiles", and the row
  // hides (BAT-03).
  class PowerProfilesService {
  public:
    PowerProfilesService();

    // The daemon runs and offers at least one of the three profiles.
    [[nodiscard]] bool available() const { return !profiles_.empty(); }
    // The bus has answered: until then "not available" only means "not known yet", and
    // Settings does not call the daemon missing (SET-15).
    [[nodiscard]] bool settled() const { return settled_; }

    // In the reference's order: power-saver, balanced, performance; others are left out.
    [[nodiscard]] const std::vector<std::string>& profiles() const { return profiles_; }
    [[nodiscard]] const std::string& active() const { return active_; }

    // Shown at once; the daemon's answer corrects it.
    void set_active(const std::string& profile);

    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    void refresh();

    dbus::Proxy proxy_;
    std::vector<std::string> profiles_;
    std::string active_;
    bool settled_ = false;
    sigc::signal<void()> signal_changed_;
  };

  // "Power Saver", "Balanced", "Performance".
  [[nodiscard]] std::string profile_label(const std::string& profile);

} // namespace shelly::services
