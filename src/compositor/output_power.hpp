#pragma once

#include <cstdint>
#include <memory>
#include <sigc++/signal.h>
#include <vector>

struct wl_display;
struct wl_output;
struct wl_registry;
struct zwlr_output_power_manager_v1;
struct zwlr_output_power_v1;

namespace shelly::compositor {

  // Every screen off and back on through wlr-output-power-management-v1 (PWR-11), the
  // generic backend's way (ARCH-12; docs/parity/idle.md, point 3). The reference has no
  // such path: elsewhere it runs `wlr-randr --off`, which disables outputs instead.
  //
  // Bound on GDK's connection with a registry of its own, every wl_output included
  // (ARCH-21). The per-output controls exist only while Shelly holds the screens off, so
  // another client may take them the rest of the time (the protocol lets one client
  // control an output at a time).
  class OutputPower {
  public:
    // `display` is GDK's wl_display; null gives an unavailable instance.
    explicit OutputPower(wl_display* display);
    ~OutputPower();
    OutputPower(const OutputPower&) = delete;
    OutputPower& operator=(const OutputPower&) = delete;

    // The compositor offers the protocol.
    [[nodiscard]] bool available() const { return manager_ != nullptr; }

    // Every output off, or on again.
    void set_all(bool on);

    // available() changed.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    struct Output;

    static void on_global(void* data, wl_registry*, std::uint32_t name, const char* interface, std::uint32_t version);
    static void on_global_remove(void* data, wl_registry*, std::uint32_t name);
    void release(Output& output);

    wl_display* display_ = nullptr;
    wl_registry* registry_ = nullptr;
    zwlr_output_power_manager_v1* manager_ = nullptr;
    std::uint32_t manager_name_ = 0;
    std::vector<std::unique_ptr<Output>> outputs_;
    sigc::signal<void()> signal_changed_;
  };

} // namespace shelly::compositor
