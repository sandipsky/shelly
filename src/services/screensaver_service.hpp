#pragma once

#include "services/dbus.hpp"

#include <cstdint>
#include <gio/gio.h>
#include <sigc++/signal.h>
#include <string>
#include <vector>

namespace shelly::services {

  // org.freedesktop.ScreenSaver, so that applications can hold the screens on while they
  // play a video (PWR-10; docs/parity/idle.md, point 7). Ported from the reference's
  // src/dbus/idle/screensaver_service.cpp:
  //
  //   - Inhibit(application_name, reason) -> cookie and UnInhibit(cookie), at
  //     /org/freedesktop/ScreenSaver and /ScreenSaver on the session bus. An application
  //     that leaves the bus loses its inhibits.
  //   - logind's BlockInhibited containing "idle" (systemd-inhibit --what=idle) counts as
  //     one more.
  //   - ActiveChanged(b) follows the lock screen.
  //
  // While another program owns the name (hypridle, a desktop's power manager) Shelly
  // waits in the queue and takes it when that program leaves.
  class ScreenSaverService {
  public:
    ScreenSaverService();
    ~ScreenSaverService();
    ScreenSaverService(const ScreenSaverService&) = delete;
    ScreenSaverService& operator=(const ScreenSaverService&) = delete;

    // Inhibits held now: applications' and logind's idle block.
    [[nodiscard]] std::size_t inhibits() const { return cookies_.size() + (logind_idle_ ? 1 : 0); }

    // The lock screen came up or went: ActiveChanged.
    void set_active(bool active);

    // inhibits() changed.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    struct Cookie {
      std::uint32_t id = 0;
      std::string application;
      std::string reason;
      std::string owner; // The client's unique bus name.
    };

    static void on_bus_acquired(GDBusConnection* connection, const gchar* name, gpointer data);
    static void on_name_acquired(GDBusConnection* connection, const gchar* name, gpointer data);
    static void on_name_lost(GDBusConnection* connection, const gchar* name, gpointer data);
    static void on_method_call(
        GDBusConnection* connection, const gchar* sender, const gchar* path, const gchar* interface,
        const gchar* method, GVariant* parameters, GDBusMethodInvocation* invocation, gpointer data
    );
    static void on_name_owner_changed(
        GDBusConnection* connection, const gchar* sender, const gchar* path, const gchar* interface,
        const gchar* signal, GVariant* parameters, gpointer data
    );

    void follow_logind();

    guint owner_id_ = 0;
    GDBusConnection* connection_ = nullptr;
    std::vector<guint> registrations_;
    guint owner_changes_ = 0;
    bool owns_name_ = false;
    std::vector<Cookie> cookies_;
    std::uint32_t next_cookie_ = 1;
    dbus::Proxy logind_;
    bool logind_idle_ = false;
    bool active_ = false;
    sigc::signal<void()> signal_changed_;
  };

} // namespace shelly::services
