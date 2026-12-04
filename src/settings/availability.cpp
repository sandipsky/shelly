#include "settings/availability.hpp"

#include "compositor/backend.hpp"
#include "core/main_context.hpp"
#include "core/serial_worker.hpp"

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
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

    // GDK's Wayland connection; null on any other display.
    wl_display* wayland_display() {
      GdkDisplay* display = gdk_display_get_default();
      return display != nullptr && GDK_IS_WAYLAND_DISPLAY(display) ? gdk_wayland_display_get_wl_display(display)
                                                                   : nullptr;
    }

  } // namespace

  WidgetAvailability::WidgetAvailability(config::Store& store)
      : store_(store), bluez_(G_BUS_TYPE_SYSTEM, "org.bluez", "/"), outputs_(wayland_display()),
        proc_stat_(readable("/proc/stat")), proc_meminfo_(readable("/proc/meminfo")),
        alive_(std::make_shared<bool>(true)), worker_(std::make_unique<SerialWorker>()) {
    // SYS-06, GPU-04: which cards and sensors this machine has. Dozens of small files,
    // so off the main loop (NFR-01).
    worker_->post([this, alive = std::weak_ptr<bool>(alive_), context = g_main_context_ref_thread_default()] {
      const bool root_disk = services::sysmon_probe::read_disk().has_value(); // DISK-10
      post_to_main_context(context, [this, alive, root_disk, machine = services::sysmon_probe::probe()]() mutable {
        if (alive.expired()) {
          return;
        }
        machine_ = std::move(machine);
        root_disk_ = root_disk;
        signal_changed_.emit();
      });
      g_main_context_unref(context);
    });
    connections_.push_back(store_.connect("widget.gpu.device", [this] { signal_changed_.emit(); }));
    bluez_.signal_changed().connect([this] { signal_changed_.emit(); });
    upower_.signal_changed().connect([this] { signal_changed_.emit(); });   // PWR-14
    profiles_.signal_changed().connect([this] { signal_changed_.emit(); }); // PWR-32
    outputs_.signal_changed().connect([this] {
      outputs_listed_ = true;
      signal_changed_.emit();
    });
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
                if (std::strcmp(interface, "ext_session_lock_manager_v1") == 0) {
                  self->saw_session_lock_ = true;
                }
                if (std::strcmp(interface, "zwlr_screencopy_manager_v1") == 0) {
                  self->saw_screencopy_ = true;
                }
                if (std::strcmp(interface, "ext_idle_notifier_v1") == 0) {
                  self->saw_idle_notify_ = true;
                }
                if (std::strcmp(interface, "zwlr_output_power_manager_v1") == 0) {
                  self->saw_output_power_ = true;
                }
                if (std::strcmp(interface, "zwlr_gamma_control_manager_v1") == 0) {
                  self->saw_gamma_ = true;
                }
              },
          .global_remove = [](void*, wl_registry*, std::uint32_t) {},
      };
      wl_display* wayland = gdk_wayland_display_get_wl_display(display);
      registry_ = wl_display_get_registry(wayland);
      wl_registry_add_listener(registry_, &kRegistry, this);
      // The answer to a sync comes after every global the registry announces at first.
      static constexpr wl_callback_listener kSynced = {
          .done = [](void* data, wl_callback* callback, std::uint32_t) {
            auto* self = static_cast<WidgetAvailability*>(data);
            wl_callback_destroy(callback);
            self->sync_ = nullptr;
            self->session_lock_ = self->saw_session_lock_;
            self->screencopy_ = self->saw_screencopy_;
            self->idle_notify_ = self->saw_idle_notify_;
            self->output_power_ = self->saw_output_power_;
            self->gamma_ = self->saw_gamma_;
            // outputs_ made its registry first, so it has seen every global by now.
            self->output_management_ = self->outputs_.available();
            self->signal_changed_.emit();
          },
      };
      sync_ = wl_display_sync(wayland);
      wl_callback_add_listener(sync_, &kSynced, this);
      wl_display_flush(wayland);
    }
    connections_.push_back(store_.connect("widget.clipboard.enabled", [this] { signal_changed_.emit(); }));
    for (const char* key : {"location.latitude", "location.longitude"}) {
      connections_.push_back(store_.connect(key, [this] { signal_changed_.emit(); }));
    }
  }

  WidgetAvailability::~WidgetAvailability() {
    alive_.reset();
    worker_.reset(); // Joins; what it posts back finds alive_ gone.
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    if (sync_ != nullptr) {
      wl_callback_destroy(sync_);
    }
    if (registry_ != nullptr) {
      wl_registry_destroy(registry_);
    }
  }

  std::optional<std::string> WidgetAvailability::lock_reason(std::string_view key) const {
    if (!session_lock_) {
      return "Not available: this compositor cannot lock the screen (it lacks ext-session-lock-v1).";
    }
    const bool needs_capture = key == "lockscreen.blurred_desktop"
        || key == "lockscreen.transition"
        || key == "lockscreen.transition_duration"
        || key == "lockscreen.edge_smoothness";
    if (needs_capture && !screencopy_) {
      return "Not available: the compositor offers no screen capture (wlr-screencopy), which this needs.";
    }
    return std::nullopt;
  }

  std::optional<std::string> WidgetAvailability::power_reason(std::string_view key) const {
    const bool timeout = key.ends_with(".screen_off_after") || key.ends_with(".suspend_after");
    if (timeout && !idle_notify_) {
      return "Not available: this compositor does not report idle time (it lacks ext-idle-notify-v1).";
    }
    // PWR-14. Not before UPower has answered: until then nothing is known to be missing.
    if (key.starts_with("power.battery.") && upower_.settled()) {
      const std::string_view what = timeout ? "times" : "values";
      if (!upower_.running()) {
        return std::format(
            "Not available: UPower is not running, so Shelly cannot tell battery from mains power. The Plugged in "
            "{} apply.",
            what
        );
      }
      if (!upower_.battery()) {
        return std::format("Not available: this machine has no battery. The Plugged in {} always apply.", what);
      }
    }
    // PWR-32
    if (key.ends_with(".refresh_rate")) {
      if (!output_management_) {
        return "Not available: this compositor cannot change display modes (it lacks wlr-output-management).";
      }
      if (outputs_listed_) {
        const std::optional<power_mode::Panel> panel = compositor::builtin_panel(outputs_.outputs());
        if (!panel) {
          return "Not available: this machine has no built-in display.";
        }
        if (power_mode::rates(*panel).size() < 2) {
          return "Not available: the built-in display offers only one refresh rate.";
        }
      }
    }
    if (key.ends_with(".power_profile") && profiles_.settled() && !profiles_.available()) {
      return "Not available: power-profiles-daemon is not running.";
    }
    // Hyprland, niri and Mango turn screens off through their own IPC (docs/parity/idle.md,
    // point 3); any other compositor needs the protocol.
    const bool native = compositor::detect([](const char* name) -> const char* { return std::getenv(name); })
        != compositor::Kind::Generic;
    if (key.ends_with(".screen_off_after") && !native && !output_power_) {
      return "Not available: this compositor cannot turn screens off (it lacks wlr-output-power-management).";
    }
    return std::nullopt;
  }

  std::vector<power_mode::Rate> WidgetAvailability::panel_rates() const {
    const std::optional<power_mode::Panel> panel = compositor::builtin_panel(outputs_.outputs());
    return panel ? power_mode::rates(*panel) : std::vector<power_mode::Rate>{};
  }

  WidgetAvailability::GpuInUse WidgetAvailability::gpu_in_use() const {
    GpuInUse out;
    if (!machine_) {
      return out;
    }
    std::vector<gpu::Kind> kinds;
    for (const services::sysmon_probe::GpuSource& source : machine_->gpus) {
      kinds.push_back(source.kind);
    }
    out.choice = gpu::choose(
        kinds, gpu::kind_from_id(store_.snapshot().get_string("widget.gpu.device")).value_or(gpu::Kind::Discrete)
    );
    if (out.choice.card) {
      out.source = &machine_->gpus[*out.choice.card];
      out.usage = out.source->has_usage();
      out.temperature = machine_->has_temperature(*out.source);
    }
    return out;
  }

  std::optional<std::string> WidgetAvailability::monitor_reason(std::string_view key) const {
    if (!machine_) {
      return std::nullopt;
    }
    if (key == "widget.cpu.value") {
      return machine_->cpu_sensor ? std::nullopt
                                  : std::optional<std::string>{"Not available: no CPU temperature sensor was found."};
    }
    const GpuInUse gpu = gpu_in_use();
    if (key == "widget.gpu.device" && !gpu.choice.has_both()) {
      // GPU-04
      return gpu.source == nullptr
          ? "Not available: no graphics card was found."
          : "Not available: this machine does not have both an integrated and a discrete graphics card.";
    }
    if (key == "widget.gpu.value" && gpu.source != nullptr && gpu.usage != gpu.temperature) {
      // GPU-05
      return gpu.usage ? "Not available: this graphics card reports only its usage."
                       : "Not available: this graphics card reports only its temperature.";
    }
    return std::nullopt;
  }

  std::optional<std::string> WidgetAvailability::monitor_shown(std::string_view key) const {
    if (!monitor_reason(key)) {
      return std::nullopt;
    }
    if (key == "widget.cpu.value") {
      return "usage";
    }
    const GpuInUse gpu = gpu_in_use();
    if (gpu.source == nullptr) {
      return std::nullopt;
    }
    if (key == "widget.gpu.device") {
      return std::string{gpu::kind_id(gpu.source->kind)};
    }
    return gpu.usage ? "usage" : "temperature";
  }

  std::optional<std::string> WidgetAvailability::sound_reason() const {
    if (!pipewire_running()) {
      return "Not available: PipeWire is not running.";
    }
    return std::nullopt;
  }

  std::optional<std::string> WidgetAvailability::night_light_reason() const {
    if (!gamma_) {
      return "Not available: this compositor cannot change colour temperature (it lacks wlr-gamma-control).";
    }
    return std::nullopt;
  }

  std::optional<std::string> WidgetAvailability::reason(std::string_view id) const {
    if (id == "cpu" && !proc_stat_) {
      return "Not available: /proc/stat cannot be read";
    }
    if (id == "ram" && !proc_meminfo_) {
      return "Not available: /proc/meminfo cannot be read";
    }
    if (id == "gpu" && machine_) {
      // GPU-13
      const GpuInUse gpu = gpu_in_use();
      if (gpu.source == nullptr) {
        return "Not available: no graphics card found";
      }
      if (!gpu.usage && !gpu.temperature) {
        return "Not available: the graphics card reports neither usage nor temperature";
      }
    }
    if (id == "disk" && !root_disk_) {
      return "Not available: the root partition does not say how full it is";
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
