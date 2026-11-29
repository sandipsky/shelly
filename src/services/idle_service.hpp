#pragma once

#include "compositor/backend.hpp"
#include "core/config/store.hpp"
#include "core/idle.hpp"
#include "services/gamepad_service.hpp"
#include "services/lock_service.hpp"
#include "services/login_session.hpp"
#include "services/screensaver_service.hpp"
#include "services/session_service.hpp"
#include "services/upower_service.hpp"

#include <cstdint>
#include <memory>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <vector>

struct wl_callback;
struct wl_display;
struct wl_registry;
struct wl_seat;
struct ext_idle_notifier_v1;

namespace shelly::services {

  // Idle handling (§6.9, PWR-10 to PWR-24; docs/parity/idle.md). The rules are
  // idle::Machine's; this service feeds it and carries out what it decides:
  //
  //   ext-idle-notify-v1     one notification per distinct timeout of both power sources,
  //                          on GDK's connection and seat (ARCH-21); the compositor counts
  //                          the time and honours Wayland idle inhibitors (PWR-10)
  //   ScreenSaver, logind    inhibits hold every action; a release counts after 1 s
  //   UPower                 the power source (PWR-13, PWR-14)
  //   game controllers       input that holds the actions back (PWR-20 to PWR-23)
  //   screens off and on     through the compositor backend (PWR-11)
  //   lock                   2 s after the screens went off, without a transition (PWR-17)
  //   suspend                the session service's Suspend, which locks first (PWR-12)
  //   waking from sleep      screens on and every countdown anew
  //
  // Without ext-idle-notify-v1 nothing happens on idle; that is logged once.
  class IdleService {
  public:
    struct Peers {
      config::Store& config;
      compositor::Backend& compositor;
      LockService& lock;
      SessionService& session;
      LoginSession& login;
      UPowerService& upower;
      ScreenSaverService& screensaver;
      GamepadService& gamepad;
    };

    // `display` and `seat` are GDK's; null gives a service that never acts.
    IdleService(Peers peers, wl_display* display, wl_seat* seat);
    ~IdleService();
    IdleService(const IdleService&) = delete;
    IdleService& operator=(const IdleService&) = delete;

    // The compositor reports idle time.
    [[nodiscard]] bool available() const { return notifier_ != nullptr && seat_ != nullptr; }

    // Shelly has the screens off (PWR-11), for what must wait until they are back (PWR-38).
    [[nodiscard]] bool screens_off() const { return machine_.screens_off(); }
    [[nodiscard]] sigc::signal<void()>& signal_screens_changed() { return signal_screens_changed_; }

  private:
    struct Notification;

    static void on_global(void* data, wl_registry*, std::uint32_t name, const char* interface, std::uint32_t version);
    static void on_global_remove(void* data, wl_registry*, std::uint32_t name);

    // New settings, a battery that came or went, screens that can or cannot be turned off.
    void configure();
    // Makes the notifications of `timeouts` anew; all of them when `all`.
    void rearm(const std::vector<std::int64_t>& timeouts);
    void drop_notifications();
    void on_idled(std::int64_t timeout);
    void on_resumed();
    void follow_power();
    void follow_inhibits();
    void apply(const idle::Effects& effects);
    void schedule();
    [[nodiscard]] idle::Settings settings() const;

    Peers p_;
    wl_display* display_ = nullptr;
    wl_seat* seat_ = nullptr;
    wl_registry* registry_ = nullptr;
    wl_callback* sync_ = nullptr;
    ext_idle_notifier_v1* notifier_ = nullptr;
    std::uint32_t notifier_name_ = 0;
    std::vector<std::unique_ptr<Notification>> notifications_;

    idle::Machine machine_;
    bool has_battery_ = false;
    bool can_power_ = false;
    sigc::connection timer_;
    sigc::connection release_timer_; // The inhibit release debounce.
    std::vector<sigc::connection> connections_;
    sigc::signal<void()> signal_screens_changed_;
  };

} // namespace shelly::services
