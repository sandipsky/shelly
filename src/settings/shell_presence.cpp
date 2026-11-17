#include "settings/shell_presence.hpp"

#include "core/log.hpp"
#include "shelly_build_config.hpp"

#include <gio/gio.h>

namespace shelly::settings {

  namespace {

    constexpr log::Domain kLog{"settings"};

  } // namespace

  ShellPresence::ShellPresence() {
    watch_ = g_bus_watch_name(
        G_BUS_TYPE_SESSION, SHELLY_APP_ID_SHELL, G_BUS_NAME_WATCHER_FLAGS_NONE,
        [](GDBusConnection*, const gchar*, const gchar*, gpointer self) {
          static_cast<ShellPresence*>(self)->set_running(true);
        },
        [](GDBusConnection*, const gchar*, gpointer self) { static_cast<ShellPresence*>(self)->set_running(false); },
        this, nullptr
    );
  }

  ShellPresence::~ShellPresence() {
    if (watch_ != 0) {
      g_bus_unwatch_name(watch_);
    }
  }

  void ShellPresence::set_running(bool running) {
    if (running_ == running) {
      return;
    }
    running_ = running;
    kLog.debug("the shell is {}", running ? "running" : "not running");
    signal_changed_.emit();
  }

} // namespace shelly::settings
