#include "settings/availability.hpp"

#include <cstring>
#include <filesystem>
#include <gdk/wayland/gdkwayland.h>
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
    // Whether the compositor offers clipboard access: its globals, read on GDK's own
    // connection (ARCH-21). They arrive on the main loop; until then, no hint.
    data_control_ = true;
    if (GdkDisplay* display = gdk_display_get_default(); display != nullptr && GDK_IS_WAYLAND_DISPLAY(display)) {
      data_control_ = false;
      static constexpr wl_registry_listener kRegistry = {
          .global =
              [](void* data, wl_registry*, std::uint32_t, const char* interface, std::uint32_t) {
                auto* self = static_cast<WidgetAvailability*>(data);
                if (!self->data_control_
                    && (std::strcmp(interface, "ext_data_control_manager_v1") == 0
                        || std::strcmp(interface, "zwlr_data_control_manager_v1") == 0)) {
                  self->data_control_ = true;
                  self->signal_changed_.emit();
                }
              },
          .global_remove = [](void*, wl_registry*, std::uint32_t) {},
      };
      registry_ = wl_display_get_registry(gdk_wayland_display_get_wl_display(display));
      wl_registry_add_listener(registry_, &kRegistry, this);
    }
    connections_.push_back(store_.connect("widget.clipboard.enabled", [this] { signal_changed_.emit(); }));
    for (const char* key : {"location.latitude", "location.longitude"}) {
      connections_.push_back(store_.connect(key, [this] { signal_changed_.emit(); }));
    }
  }

  WidgetAvailability::~WidgetAvailability() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    if (registry_ != nullptr) {
      wl_registry_destroy(registry_);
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
    if (id == "clipboard") {
      if (!store_.snapshot().get_bool("widget.clipboard.enabled")) {
        return "Not available: clipboard history is off";
      }
      if (!data_control_) {
        return "Not available: the compositor offers no clipboard access (data-control)";
      }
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
