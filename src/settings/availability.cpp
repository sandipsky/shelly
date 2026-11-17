#include "settings/availability.hpp"

#include <filesystem>
#include <glib.h>
#include <glib/gstdio.h>
#include <unistd.h>

namespace shelly::settings {

  namespace {

    bool readable(const char* path) { return g_access(path, R_OK) == 0; }

    // PipeWire listens on $XDG_RUNTIME_DIR/pipewire-0 (or $PIPEWIRE_REMOTE).
    bool pipewire_running() {
      const char* runtime = g_get_user_runtime_dir();
      const char* remote = g_getenv("PIPEWIRE_REMOTE");
      const std::filesystem::path socket = std::filesystem::path(runtime) / (remote != nullptr ? remote : "pipewire-0");
      std::error_code error;
      return std::filesystem::exists(socket, error);
    }

  } // namespace

  WidgetAvailability::WidgetAvailability(config::Store& store)
      : store_(store), bluez_(G_BUS_TYPE_SYSTEM, "org.bluez", "/"), proc_stat_(readable("/proc/stat")),
        proc_meminfo_(readable("/proc/meminfo")) {
    bluez_.signal_changed().connect([this] { signal_changed_.emit(); });
    for (const char* key : {"location.latitude", "location.longitude"}) {
      connections_.push_back(store_.connect(key, [this] { signal_changed_.emit(); }));
    }
  }

  WidgetAvailability::~WidgetAvailability() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  std::optional<std::string> WidgetAvailability::reason(std::string_view id) const {
    if (id == "cpu" && !proc_stat_) {
      return "Not available: /proc/stat cannot be read";
    }
    if (id == "ram" && !proc_meminfo_) {
      return "Not available: /proc/meminfo cannot be read";
    }
    if (id == "audio" && !pipewire_running()) {
      return "Not available: PipeWire is not running";
    }
    if (id == "bluetooth" && bluez_.paths_with("org.bluez.Adapter1").empty()) {
      return "Not available: no Bluetooth adapter";
    }
    if (id == "weather") {
      const config::Snapshot& snapshot = store_.snapshot();
      if (!snapshot.is_set("location.latitude") || !snapshot.is_set("location.longitude")) {
        return "Not available until a location is set";
      }
    }
    return std::nullopt;
  }

} // namespace shelly::settings
