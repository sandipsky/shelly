#pragma once

#include "core/config/store.hpp"
#include "core/night_light.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <vector>

struct wl_callback;
struct wl_display;
struct wl_output;
struct wl_registry;
struct zwlr_gamma_control_manager_v1;

namespace shelly::services {

  // Night light (§6.10, NL-01 to NL-13; docs/parity/nightlight.md), ported from the
  // reference's src/system/gamma_service.cpp: the colour temperature of every output
  // through wlr-gamma-control on GDK's connection (ARCH-21), following [nightlight] and
  // the schedule keys of [location]. The maths is core/night_light.
  //
  //   - Enabling, disabling and force apply at once; disabling releases gamma control,
  //     which gives the compositor its own colours back (NL-10).
  //   - The schedule fades over an hour centred on each boundary, anchored to the wall
  //     clock, uploading only when the rounded temperature changes.
  //   - The schedule is looked at again at the next boundary or after a minute, and at
  //     once after waking from sleep (refresh()).
  class NightLightService {
  public:
    // `display` is GDK's wl_display; null gives an unavailable service.
    NightLightService(config::Store& config, wl_display* display);
    ~NightLightService();
    NightLightService(const NightLightService&) = delete;
    NightLightService& operator=(const NightLightService&) = delete;

    // NL-12: the compositor offers gamma control.
    [[nodiscard]] bool available() const { return manager_ != nullptr; }

    // The outputs to colour: the shell passes GDK's monitors' wl_outputs as they change.
    void set_outputs(std::vector<wl_output*> outputs);

    // Looks at the clock again (after waking from sleep).
    void refresh() { apply(); }

    // For the OSD (docs/parity/nightlight.md, point 5).
    [[nodiscard]] bool enabled() const;
    [[nodiscard]] bool forced() const;
    // The schedule says night now.
    [[nodiscard]] bool night() const;
    // The temperature applied now; nothing while released.
    [[nodiscard]] std::optional<int> kelvin() const { return current_; }

    // [nightlight] enabled or force changed: the explicit toggles the OSD shows.
    [[nodiscard]] sigc::signal<void()>& signal_toggled() { return signal_toggled_; }

  private:
    struct Output;

    static void on_global(void* data, wl_registry*, std::uint32_t name, const char* interface, std::uint32_t version);
    static void on_global_remove(void* data, wl_registry*, std::uint32_t name);

    void apply();
    void release();
    void sync_controls();
    void upload(Output& output);
    [[nodiscard]] night_light::Schedule schedule() const;
    [[nodiscard]] night_light::Temperatures temperatures() const;

    config::Store& config_;
    wl_display* display_ = nullptr;
    wl_registry* registry_ = nullptr;
    wl_callback* sync_ = nullptr;
    zwlr_gamma_control_manager_v1* manager_ = nullptr;
    std::uint32_t manager_name_ = 0;
    std::vector<wl_output*> outputs_;
    std::vector<std::unique_ptr<Output>> controls_;
    std::optional<int> current_;
    sigc::connection schedule_timer_;
    sigc::connection ramp_timer_;
    std::vector<sigc::connection> connections_;
    sigc::signal<void()> signal_toggled_;
  };

} // namespace shelly::services
