#pragma once

#include "compositor/output_management.hpp"
#include "core/config/store.hpp"
#include "core/power_mode.hpp"
#include "services/dbus.hpp"
#include "services/power_profiles_service.hpp"
#include "services/sysmon_probe.hpp"
#include "services/upower_service.hpp"

#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>
#include <string_view>
#include <vector>

struct wl_callback;
struct wl_registry;

namespace shelly {
  class SerialWorker;
}

namespace shelly::settings {

  // Whether a built widget can show anything on this system, for the widget editor's
  // "not available" hint (WGT-03, SET-15). Settings runs apart from the shell, so it asks
  // the system itself, cheaply, rather than the shell (D111):
  //
  //   cpu, ram    the /proc file the system monitor reads
  //   gpu         a graphics card under /sys/class/drm that reports something (GPU-13)
  //   disk        a root filesystem that says how full it is (DISK-10)
  //   audio       PipeWire's socket
  //   bluetooth   an adapter in BlueZ's object tree
  //   weather     a place set in [location]
  //   clipboard   history switched on, and a data-control protocol among the
  //               compositor's globals (ARCH-27)
  //
  // Network and Battery stay on the bar without their services (NET-04, BAT-05), so
  // they never get a hint.
  class WidgetAvailability {
  public:
    explicit WidgetAvailability(config::Store& store);
    ~WidgetAvailability();
    WidgetAvailability(const WidgetAvailability&) = delete;
    WidgetAvailability& operator=(const WidgetAvailability&) = delete;

    // Why the widget cannot show anything, or nothing when it can.
    [[nodiscard]] std::optional<std::string> reason(std::string_view id) const;

    // Why a [lockscreen] setting cannot work here (LOCK-20, SET-15): the compositor lacks
    // ext-session-lock-v1, or, for the transition and the desktop capture, wlr-screencopy.
    [[nodiscard]] std::optional<std::string> lock_reason(std::string_view key) const;

    // Why a [power] setting cannot work here (SET-15): the compositor reports no idle time
    // (ext-idle-notify-v1); the On battery group on a machine without a battery (PWR-14);
    // screen-off where the screens cannot be turned off (docs/parity/idle.md, point 3);
    // a refresh rate without a built-in display that offers two, or without
    // wlr-output-management; a power profile without power-profiles-daemon (PWR-32).
    [[nodiscard]] std::optional<std::string> power_reason(std::string_view key) const;

    // PWR-32: the rates the built-in display offers, ascending, for the Refresh rate rows.
    // Empty without one, and until the compositor has listed its outputs.
    [[nodiscard]] std::vector<power_mode::Rate> panel_rates() const;
    // Whether panel_rates() is the compositor's answer yet, and not just an empty start.
    [[nodiscard]] bool panel_rates_known() const { return outputs_listed_; }
    // The profiles power-profiles-daemon offers; empty while it is away.
    [[nodiscard]] const std::vector<std::string>& power_profiles() const { return profiles_.profiles(); }

    // Why a setting of the CPU or GPU widget cannot work here (SET-15): the CPU's Value
    // without a temperature sensor (SYS-06); the GPU's card without both kinds in the
    // machine (GPU-04); the GPU's Value for a card that reports one figure only (GPU-05).
    // Nothing until the machine has been looked at.
    [[nodiscard]] std::optional<std::string> monitor_reason(std::string_view key) const;
    // What such a row is showing while it cannot be changed: the value in effect.
    [[nodiscard]] std::optional<std::string> monitor_shown(std::string_view key) const;

    // Why no sound can be played here (SND-17, SET-15): PipeWire is not running.
    [[nodiscard]] std::optional<std::string> sound_reason() const;

    // Why night light cannot work here (NL-12): no wlr-gamma-control.
    [[nodiscard]] std::optional<std::string> night_light_reason() const;

    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    // The card the GPU widget reads with the device stored now, and what the machine has.
    struct GpuInUse {
      gpu::Choice choice;
      const services::sysmon_probe::GpuSource* source = nullptr;
      bool usage = false;
      bool temperature = false;
    };
    [[nodiscard]] GpuInUse gpu_in_use() const;

    config::Store& store_;
    dbus::ObjectManager bluez_;
    services::UPowerService upower_;
    services::PowerProfilesService profiles_;
    // The outputs and their modes, read on GDK's own connection (ARCH-21).
    compositor::OutputManagement outputs_;
    bool outputs_listed_ = false; // The compositor has sent its first list.
    bool proc_stat_ = true;
    bool proc_meminfo_ = true;
    // The cards and sensors, looked for on a worker (NFR-01); nothing until it is back.
    std::optional<services::sysmon_probe::Probe> machine_;
    bool root_disk_ = true; // The root filesystem answered, on the same worker.
    std::shared_ptr<bool> alive_;
    std::unique_ptr<SerialWorker> worker_;
    wl_registry* registry_ = nullptr;
    wl_callback* sync_ = nullptr;
    bool data_control_ = false;
    // Assumed until the compositor's first list of globals is complete.
    bool session_lock_ = true;
    bool screencopy_ = true;
    bool idle_notify_ = true;
    bool output_power_ = true;
    bool gamma_ = true;
    bool output_management_ = true;
    bool saw_session_lock_ = false;
    bool saw_screencopy_ = false;
    bool saw_idle_notify_ = false;
    bool saw_output_power_ = false;
    bool saw_gamma_ = false;
    std::vector<sigc::connection> connections_;
    sigc::signal<void()> signal_changed_;
  };

} // namespace shelly::settings
