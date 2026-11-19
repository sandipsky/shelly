#include "compositor/backend.hpp"

#include "compositor/generic/generic_backend.hpp"
#include "compositor/hyprland/hyprland_backend.hpp"
#include "compositor/mango/mango_backend.hpp"
#include "compositor/niri/niri_backend.hpp"
#include "core/log.hpp"

#include <cstdlib>
#include <gdk/wayland/gdkwayland.h>

namespace shelly::compositor {

  namespace {

    constexpr log::Domain kLog{"compositor"};

    wl_display* gdk_wl_display() {
      GdkDisplay* display = gdk_display_get_default();
      if (display == nullptr || !GDK_IS_WAYLAND_DISPLAY(display)) {
        return nullptr;
      }
      return gdk_wayland_display_get_wl_display(GDK_WAYLAND_DISPLAY(display));
    }

  } // namespace

  std::string_view kind_name(Kind kind) {
    switch (kind) {
    case Kind::Hyprland:
      return "hyprland";
    case Kind::Niri:
      return "niri";
    case Kind::Mango:
      return "mango";
    case Kind::Generic:
      return "generic";
    }
    return "generic";
  }

  Kind detect(Environment environment) {
    const auto is_set = [environment](const char* name) {
      const char* value = environment(name);
      return value != nullptr && value[0] != '\0';
    };
    // Each compositor exports a variable naming its own IPC endpoint. The order is the
    // reference's (docs/parity/compositor-hyprland.md, "Detection").
    if (is_set("NIRI_SOCKET")) {
      return Kind::Niri;
    }
    if (is_set("HYPRLAND_INSTANCE_SIGNATURE")) {
      return Kind::Hyprland;
    }
    if (is_set("MANGO_INSTANCE_SIGNATURE")) {
      return Kind::Mango;
    }
    return Kind::Generic;
  }

  std::string Backend::focused_output() const {
    for (const Workspace& workspace : workspaces()) {
      if (workspace.focused && !workspace.output.empty()) {
        return workspace.output;
      }
    }
    const std::optional<Window>& window = active_window();
    return window ? window->output : std::string{};
  }

  // The reference's activeWorkspaceHasWindows (src/shell/bar/bar.cpp) for compositors that
  // count windows per workspace: Hyprland, niri and Mango have no minimised windows to leave
  // out, so the active workspace's `occupied` is the answer.
  bool Backend::active_workspace_has_windows(const std::string& output) const {
    for (const Workspace& workspace : workspaces()) {
      if (workspace.active && workspace.output == output) {
        return workspace.occupied;
      }
    }
    return false;
  }

  const std::vector<Output>& Backend::outputs() const {
    static const std::vector<Output> kNone;
    return outputs_ ? outputs_->outputs() : kNone;
  }

  void Backend::set_output_mode(const std::string& output, std::size_t mode) {
    if (outputs_) {
      outputs_->set_mode(output, mode);
    }
  }

  void Backend::attach_output_management(std::unique_ptr<OutputManagement> outputs) {
    outputs_ = std::move(outputs);
    if (outputs_) {
      outputs_->signal_changed().connect([this] { signal_outputs_changed_.emit(); });
    }
  }

  void Backend::watch_fullscreen(bool active) {
    if (fullscreen_) {
      fullscreen_->set_active(active);
    }
  }

  bool Backend::any_window_fullscreen() const { return fullscreen_ && fullscreen_->any_fullscreen(); }

  void Backend::attach_fullscreen_watch(std::unique_ptr<FullscreenWatch> watch) {
    fullscreen_ = std::move(watch);
    if (fullscreen_) {
      fullscreen_->signal_changed().connect([this] { signal_fullscreen_changed_.emit(); });
    }
  }

  bool Backend::can_power_outputs() const {
    return capabilities().output_power || (output_power_ && output_power_->available());
  }

  void Backend::set_output_power(bool on) {
    if (capabilities().output_power) {
      power_outputs(on);
    } else if (output_power_) {
      output_power_->set_all(on);
    }
  }

  void Backend::attach_output_power(std::unique_ptr<OutputPower> power) {
    output_power_ = std::move(power);
    if (output_power_) {
      output_power_->signal_changed().connect([this] { signal_availability_changed_.emit(); });
    }
  }

  namespace {

    std::unique_ptr<Backend> create_for_environment() {
      const Kind kind = detect([](const char* name) -> const char* { return std::getenv(name); });

      switch (kind) {
      case Kind::Niri:
        kLog.debug("compositor: niri, socket {}", std::getenv("NIRI_SOCKET"));
        return std::make_unique<NiriBackend>(std::getenv("NIRI_SOCKET"));

      case Kind::Hyprland:
        if (std::optional<HyprlandBackend::Paths> paths = HyprlandBackend::find_paths()) {
          kLog.debug("compositor: hyprland, sockets {} and {}", paths->requests, paths->events);
          return std::make_unique<HyprlandBackend>(
              std::move(*paths), std::make_unique<GenericBackend>(gdk_wl_display())
          );
        }
        kLog.warning(
            "HYPRLAND_INSTANCE_SIGNATURE is set but Hyprland's socket directory is missing; "
            "using the generic Wayland protocols"
        );
        break;

      case Kind::Mango:
        if (std::optional<std::string> socket = MangoBackend::find_socket()) {
          kLog.debug("compositor: mango, socket {}", *socket);
          return std::make_unique<MangoBackend>(std::move(*socket));
        }
        kLog.warning("MANGO_INSTANCE_SIGNATURE is not a usable socket; using the generic Wayland protocols");
        break;

      case Kind::Generic:
        kLog.debug("compositor: none recognised; using the generic Wayland protocols");
        break;
      }
      // ARCH-12: other compositors, and a recognised one whose IPC is missing.
      return std::make_unique<GenericBackend>(gdk_wl_display());
    }

  } // namespace

  std::unique_ptr<Backend> create_backend() {
    std::unique_ptr<Backend> backend = create_for_environment();
    // Outputs and modes are the same for every compositor (D129).
    backend->attach_output_management(std::make_unique<OutputManagement>(gdk_wl_display()));
    backend->attach_fullscreen_watch(std::make_unique<FullscreenWatch>(gdk_wl_display()));
    // PWR-11 for compositors without a way of their own (docs/parity/idle.md, point 3).
    backend->attach_output_power(std::make_unique<OutputPower>(gdk_wl_display()));
    return backend;
  }

} // namespace shelly::compositor
