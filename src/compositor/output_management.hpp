#pragma once

#include "core/power_mode.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>
#include <vector>

struct wl_display;
struct wl_registry;
struct zwlr_output_manager_v1;
struct zwlr_output_head_v1;
struct zwlr_output_mode_v1;
struct zwlr_output_configuration_v1;

namespace shelly::compositor {

  // One mode of an output, as the compositor lists it.
  struct OutputMode {
    int width = 0;
    int height = 0;
    int refresh_mhz = 0; // 0 for a mode without a fixed rate.
    bool preferred = false;

    bool operator==(const OutputMode&) const = default;
  };

  // An output with its modes (ARCH-11).
  struct Output {
    std::string name; // Connector name: "eDP-1", "DP-2".
    bool enabled = false;
    std::vector<OutputMode> modes;
    std::ptrdiff_t current = -1; // Index into `modes`; -1 for a custom mode or none.
    int transform = 0;           // wl_output's transform, 0 to 7; orients screen captures (LOCK-07).

    bool operator==(const Output&) const = default;
  };

  // The built-in display among `outputs` (PWR-31): the first that is on, else the first;
  // nothing on a machine without one. The shell switches its rate with the power source,
  // and Settings lists its rates, from this same picture (PWR-32).
  [[nodiscard]] std::optional<power_mode::Panel> builtin_panel(const std::vector<Output>& outputs);

  // Outputs, their modes, and switching an output to another of its modes, through
  // wlr-output-management (BAT-03 row 4; docs/parity/battery.md, D129). The same for every
  // backend: the reference has nothing to port here, and the protocol is temporary by
  // design, so a change never touches the compositor's own configuration (BAT-03).
  //
  // Bound on GDK's connection with a registry of its own (ARCH-21); every event arrives
  // on the main loop. Without the protocol the list is empty.
  //
  // The list follows the manager's "done", which closes each batch of changes, and also
  // what a head or mode reports when no "done" follows: Hyprland 0.57 sends a head's new
  // current mode after a mode change and nothing after it, which left the list at the old
  // rate (D275).
  class OutputManagement {
  public:
    // `display` is GDK's wl_display; null gives an empty, unavailable instance.
    explicit OutputManagement(wl_display* display);
    ~OutputManagement();
    OutputManagement(const OutputManagement&) = delete;
    OutputManagement& operator=(const OutputManagement&) = delete;

    // The compositor offers the protocol at a version that can set modes.
    [[nodiscard]] bool available() const;

    [[nodiscard]] const std::vector<Output>& outputs() const { return outputs_; }

    // Switches `output` to its mode `mode` (an index into Output::modes). Every other
    // output keeps what it has. The result arrives as a change of outputs(); a refused
    // change is logged and leaves things as they were.
    void set_mode(const std::string& output, std::size_t mode);

    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    struct Head;
    struct Mode;
    struct Configuration;
    struct ManagerEvents;

    static void on_global(void* data, wl_registry*, std::uint32_t name, const char* interface, std::uint32_t version);
    static void on_global_remove(void* data, wl_registry*, std::uint32_t name);

    void attach_head(zwlr_output_head_v1* handle);
    void finish_batch(std::uint32_t serial);
    void drop_manager();
    void destroy_head(Head& head);
    void publish();
    // A head or mode reported something: published at the next "done", or shortly after
    // the last such report when none comes.
    void touched();
    void apply(const std::string& output, std::size_t mode, int attempt);

    wl_display* display_ = nullptr;
    wl_registry* registry_ = nullptr;
    zwlr_output_manager_v1* manager_ = nullptr;
    std::uint32_t manager_name_ = 0;
    std::uint32_t version_ = 0;
    std::uint32_t serial_ = 0;
    std::vector<std::unique_ptr<Head>> heads_;
    std::vector<std::unique_ptr<Configuration>> configurations_;
    std::vector<Output> outputs_;
    sigc::connection grace_; // Runs out when reports were not closed by a "done".
    sigc::signal<void()> signal_changed_;
  };

} // namespace shelly::compositor
