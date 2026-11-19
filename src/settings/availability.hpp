#pragma once

#include "core/config/store.hpp"
#include "services/dbus.hpp"
#include "services/upower_service.hpp"

#include <optional>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>
#include <string_view>
#include <vector>

struct wl_callback;
struct wl_registry;

namespace shelly::settings {

  // Whether a built widget can show anything on this system, for the widget editor's
  // "not available" hint (WGT-03, SET-15). Settings runs apart from the shell, so it asks
  // the system itself, cheaply, rather than the shell (D111):
  //
  //   cpu, ram    the /proc file the system monitor reads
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
    // (ext-idle-notify-v1); the On battery pair on a machine without a battery (PWR-14);
    // screen-off where the screens cannot be turned off (docs/parity/idle.md, point 3).
    [[nodiscard]] std::optional<std::string> power_reason(std::string_view key) const;

    // Why night light cannot work here (NL-12): no wlr-gamma-control.
    [[nodiscard]] std::optional<std::string> night_light_reason() const;

    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    config::Store& store_;
    dbus::ObjectManager bluez_;
    services::UPowerService upower_;
    bool proc_stat_ = true;
    bool proc_meminfo_ = true;
    wl_registry* registry_ = nullptr;
    wl_callback* sync_ = nullptr;
    bool data_control_ = false;
    // Assumed until the compositor's first list of globals is complete.
    bool session_lock_ = true;
    bool screencopy_ = true;
    bool idle_notify_ = true;
    bool output_power_ = true;
    bool gamma_ = true;
    bool saw_session_lock_ = false;
    bool saw_screencopy_ = false;
    bool saw_idle_notify_ = false;
    bool saw_output_power_ = false;
    bool saw_gamma_ = false;
    std::vector<sigc::connection> connections_;
    sigc::signal<void()> signal_changed_;
  };

} // namespace shelly::settings
