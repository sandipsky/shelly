// The notification handling and the ScreenSaver release debounce follow Noctalia 5.5.0,
// src/idle/idle_manager.cpp. Copyright (c) 2026 noctalia-dev. MIT licence; see
// THIRD_PARTY_NOTICES.md.

#include "services/idle_service.hpp"

#include "core/log.hpp"
#include "ext-idle-notify-v1-client-protocol.h"

#include <algorithm>
#include <cstring>
#include <glib.h>
#include <glibmm/main.h>
#include <wayland-client.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"idle"};

    // Browsers renew a ScreenSaver inhibit by dropping it and taking a new one (gaps of
    // 370 to 660 ms in the reference's measurements); only a release that lasts counts.
    constexpr unsigned kInhibitReleaseMs = 1000;

    // Version 2 adds input-only notifications, which Shelly does not use.
    constexpr std::uint32_t kNotifierVersion = 2;

    idle::Ms now_ms() { return g_get_monotonic_time() / 1000; }

  } // namespace

  struct IdleService::Notification {
    IdleService* owner = nullptr;
    std::int64_t timeout = 0;
    ext_idle_notification_v1* handle = nullptr;

    static void on_idled(void* data, ext_idle_notification_v1*) {
      auto* self = static_cast<Notification*>(data);
      self->owner->on_idled(self->timeout);
    }
    static void on_resumed(void* data, ext_idle_notification_v1*) {
      static_cast<Notification*>(data)->owner->on_resumed();
    }

    static constexpr ext_idle_notification_v1_listener kListener = {
        .idled = &on_idled,
        .resumed = &on_resumed,
    };
  };

  IdleService::IdleService(Peers peers, wl_display* display, wl_seat* seat)
      : p_(peers), display_(display), seat_(seat) {
    if (display_ != nullptr) {
      static constexpr wl_registry_listener kRegistry = {
          .global = &IdleService::on_global,
          .global_remove = &IdleService::on_global_remove,
      };
      registry_ = wl_display_get_registry(display_);
      wl_registry_add_listener(registry_, &kRegistry, this);
      // The answer comes after every global announced at first: then it is known whether
      // the compositor reports idle time at all.
      static constexpr wl_callback_listener kSynced = {
          .done = [](void* data, wl_callback* callback, std::uint32_t) {
            auto* self = static_cast<IdleService*>(data);
            wl_callback_destroy(callback);
            self->sync_ = nullptr;
            if (self->notifier_ == nullptr) {
              kLog.info(
                  "this compositor does not report idle time (ext-idle-notify-v1): screens never turn off and "
                  "the machine never suspends on idle"
              );
            }
          },
      };
      sync_ = wl_display_sync(display_);
      wl_callback_add_listener(sync_, &kSynced, this);
      wl_display_flush(display_);
    }
    if (seat_ == nullptr) {
      kLog.info("no Wayland seat: idle time cannot be followed");
    }

    for (const char* key :
         {"power.battery.screen_off_after", "power.battery.suspend_after", "power.plugged_in.screen_off_after",
          "power.plugged_in.suspend_after"}) {
      connections_.push_back(p_.config.connect(key, [this] { configure(); }));
    }
    connections_.push_back(p_.upower.signal_changed().connect([this] { follow_power(); }));
    connections_.push_back(p_.compositor.signal_availability_changed().connect([this] {
      if (p_.compositor.can_power_outputs() != can_power_) {
        configure();
      }
    }));
    connections_.push_back(p_.screensaver.signal_changed().connect([this] { follow_inhibits(); }));
    connections_.push_back(p_.gamepad.signal_input().connect([this](std::int64_t at) {
      apply(machine_.controller_input(at));
      schedule();
    }));
    // docs/parity/idle.md, point 10: back from sleep, the screens come on and every
    // countdown starts again.
    connections_.push_back(p_.login.signal_prepare_for_sleep().connect([this](bool sleeping) {
      if (sleeping) {
        return;
      }
      kLog.debug("back from sleep: idle countdowns start again");
      apply(machine_.woke());
      rearm(machine_.timeouts());
      schedule();
    }));

    configure();
    follow_inhibits();
  }

  IdleService::~IdleService() {
    timer_.disconnect();
    release_timer_.disconnect();
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    p_.gamepad.set_active(false);
    // Screens Shelly turned off do not stay off because it stopped.
    if (machine_.screens_off()) {
      p_.compositor.set_output_power(true);
      p_.lock.set_screens_off(false);
    }
    drop_notifications();
    if (notifier_ != nullptr) {
      ext_idle_notifier_v1_destroy(notifier_);
    }
    if (sync_ != nullptr) {
      wl_callback_destroy(sync_);
    }
    if (registry_ != nullptr) {
      wl_registry_destroy(registry_);
    }
    if (display_ != nullptr) {
      wl_display_flush(display_);
    }
  }

  void IdleService::on_global(
      void* data, wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t version
  ) {
    auto* self = static_cast<IdleService*>(data);
    if (std::strcmp(interface, ext_idle_notifier_v1_interface.name) != 0 || self->notifier_ != nullptr) {
      return;
    }
    self->notifier_name_ = name;
    self->notifier_ = static_cast<ext_idle_notifier_v1*>(
        wl_registry_bind(registry, name, &ext_idle_notifier_v1_interface, std::min(version, kNotifierVersion))
    );
    kLog.debug("ext-idle-notify-v1 version {}", std::min(version, kNotifierVersion));
    self->configure();
  }

  void IdleService::on_global_remove(void* data, wl_registry*, std::uint32_t name) {
    auto* self = static_cast<IdleService*>(data);
    if (self->notifier_ == nullptr || name != self->notifier_name_) {
      return;
    }
    self->drop_notifications();
    ext_idle_notifier_v1_destroy(self->notifier_);
    self->notifier_ = nullptr;
    self->configure();
  }

  idle::Settings IdleService::settings() const {
    const config::Snapshot& s = p_.config.snapshot();
    idle::Settings out{
        .battery = {s.get_int("power.battery.screen_off_after"), s.get_int("power.battery.suspend_after")},
        .plugged_in = {s.get_int("power.plugged_in.screen_off_after"), s.get_int("power.plugged_in.suspend_after")},
    };
    // docs/parity/idle.md, point 3: screens that cannot be turned off are not, and the lock
    // of PWR-17 that would follow does not happen either.
    if (!can_power_) {
      out.battery.screen_off = 0;
      out.plugged_in.screen_off = 0;
    }
    return out;
  }

  void IdleService::configure() {
    has_battery_ = p_.upower.battery().has_value();
    can_power_ = p_.compositor.can_power_outputs();
    const idle::Settings wanted = settings();
    apply(machine_.configure(wanted, has_battery_));
    apply(machine_.set_on_battery(p_.upower.on_battery(), now_ms()));
    drop_notifications();
    rearm(machine_.timeouts());
    // PWR-20: controllers matter only while something can happen on idle (NFR-02).
    p_.gamepad.set_active(available() && !machine_.timeouts().empty());
    const idle::Timeouts current = machine_.current();
    kLog.debug(
        "{}: screens off after {} s, suspend after {} s ({}{})", machine_.on_battery() ? "on battery" : "plugged in",
        current.screen_off, current.suspend, has_battery_ ? "battery present" : "no battery",
        can_power_ ? "" : "; this compositor cannot turn screens off"
    );
    schedule();
  }

  void IdleService::drop_notifications() {
    for (const std::unique_ptr<Notification>& notification : notifications_) {
      ext_idle_notification_v1_destroy(notification->handle);
    }
    notifications_.clear();
  }

  void IdleService::rearm(const std::vector<std::int64_t>& timeouts) {
    if (!available()) {
      return;
    }
    for (const std::int64_t timeout : timeouts) {
      std::erase_if(notifications_, [timeout](const std::unique_ptr<Notification>& notification) {
        if (notification->timeout != timeout) {
          return false;
        }
        ext_idle_notification_v1_destroy(notification->handle);
        return true;
      });
      auto notification = std::make_unique<Notification>();
      notification->owner = this;
      notification->timeout = timeout;
      notification->handle =
          ext_idle_notifier_v1_get_idle_notification(notifier_, static_cast<std::uint32_t>(timeout * 1000), seat_);
      ext_idle_notification_v1_add_listener(notification->handle, &Notification::kListener, notification.get());
      notifications_.push_back(std::move(notification));
    }
    wl_display_flush(display_);
  }

  void IdleService::on_idled(std::int64_t timeout) {
    kLog.debug("idle for {} s", timeout);
    apply(machine_.idled(timeout, now_ms()));
    schedule();
  }

  void IdleService::on_resumed() {
    apply(machine_.resumed());
    schedule();
  }

  void IdleService::follow_power() {
    if (p_.upower.battery().has_value() != has_battery_) {
      configure(); // PWR-14: the On battery pair applies only with a battery.
      return;
    }
    const bool was = machine_.on_battery();
    apply(machine_.set_on_battery(p_.upower.on_battery(), now_ms())); // PWR-13
    if (machine_.on_battery() != was) {
      kLog.debug("{}", machine_.on_battery() ? "on battery" : "plugged in");
    }
    schedule();
  }

  void IdleService::follow_inhibits() {
    const std::size_t inhibits = p_.screensaver.inhibits();
    if (inhibits > 0) {
      if (release_timer_.connected()) {
        release_timer_.disconnect();
        kLog.debug("inhibit renewed within a second; idle countdowns keep running");
      }
      if (!machine_.inhibited()) {
        machine_.set_inhibited(true);
        kLog.info("idle actions held by {} inhibit(s)", inhibits);
        schedule();
      }
      return;
    }
    if (!machine_.inhibited() || release_timer_.connected()) {
      return;
    }
    release_timer_ = Glib::signal_timeout().connect(
        [this] {
          if (p_.screensaver.inhibits() == 0) {
            // Notifications that went idle meanwhile cannot fire again before activity:
            // their countdowns start at the release (docs/parity/idle.md, point 7).
            machine_.set_inhibited(false);
            const std::vector<std::int64_t> restart = machine_.restartable();
            rearm(restart);
            machine_.restarted(restart);
            kLog.info("inhibits released; idle countdowns start again");
            schedule();
          }
          return false;
        },
        kInhibitReleaseMs
    );
  }

  void IdleService::apply(const idle::Effects& effects) {
    if (effects.screens_on) {
      kLog.info("activity: screens on");
      p_.compositor.set_output_power(true);
      p_.lock.set_screens_off(false);
    }
    if (effects.screens_off) {
      kLog.info("idle: screens off");
      p_.lock.set_screens_off(true); // A lock from now on has no transition (LOCK-07).
      p_.compositor.set_output_power(false);
    }
    if (effects.screens_on || effects.screens_off) {
      signal_screens_changed_.emit();
    }
    if (effects.suspend) {
      kLog.info("idle: suspending");
      p_.session.run(SessionAction::Suspend); // PWR-12: locks first when the lock screen says so.
    }
    if (effects.lock && !p_.lock.active()) {
      // PWR-17. Nothing when the lock screen is off or unavailable.
      if (const std::optional<std::string> reason = p_.lock.unavailable_reason()) {
        kLog.debug("not locking after screen-off: {}", *reason);
      } else {
        kLog.info("idle: locking, {} ms after the screens went off", idle::kLockAfterScreenOffMs);
        if (const std::optional<std::string> refused = p_.lock.lock()) {
          kLog.warning("cannot lock after screen-off: {}", *refused);
        }
      }
    }
  }

  void IdleService::schedule() {
    timer_.disconnect();
    const std::optional<idle::Ms> deadline = machine_.deadline();
    if (!deadline) {
      return;
    }
    const idle::Ms delay = std::max<idle::Ms>(0, *deadline - now_ms());
    kLog.debug("next idle check in {} ms", delay);
    timer_ = Glib::signal_timeout().connect(
        [this] {
          apply(machine_.tick(now_ms()));
          schedule();
          return false;
        },
        static_cast<unsigned>(delay)
    );
  }

} // namespace shelly::services
