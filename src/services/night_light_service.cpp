// Gamma control, the schedule following and the instant toggles follow Noctalia 5.5.0,
// src/system/gamma_service.cpp. Copyright (c) 2026 noctalia-dev. MIT licence; see
// THIRD_PARTY_NOTICES.md.

#include "services/night_light_service.hpp"

#include "core/log.hpp"
#include "wlr-gamma-control-unstable-v1-client-protocol.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <format>
#include <glibmm/main.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"nightlight"};

    // Appendix A's defaults, should a value ever fail to read as HH:MM.
    constexpr int kDefaultNightStarts = 20 * 60 + 30;
    constexpr int kDefaultDayStarts = 7 * 60 + 30;

  } // namespace

  struct NightLightService::Output {
    NightLightService* owner = nullptr;
    wl_output* output = nullptr;
    zwlr_gamma_control_v1* control = nullptr;
    std::uint32_t size = 0;
    bool failed = false; // Not asked again until the outputs change.

    static void on_gamma_size(void* data, zwlr_gamma_control_v1*, std::uint32_t size) {
      auto* self = static_cast<Output*>(data);
      self->size = size;
      if (self->owner->current_) {
        self->owner->upload(*self);
      }
    }

    // Another client holds gamma (wlsunset, gammastep), or the output went.
    static void on_failed(void* data, zwlr_gamma_control_v1*) {
      auto* self = static_cast<Output*>(data);
      kLog.warning_once(
          "failed",
          "the compositor refused gamma control for an output: another program (wlsunset, gammastep) may hold it, "
          "or the output takes no gamma ramp"
      );
      zwlr_gamma_control_v1_destroy(self->control);
      self->control = nullptr;
      self->size = 0;
      self->failed = true;
    }

    static constexpr zwlr_gamma_control_v1_listener kListener = {
        .gamma_size = &on_gamma_size,
        .failed = &on_failed,
    };
  };

  NightLightService::NightLightService(config::Store& config, wl_display* display)
      : config_(config), display_(display) {
    if (display_ != nullptr) {
      static constexpr wl_registry_listener kRegistry = {
          .global = &NightLightService::on_global,
          .global_remove = &NightLightService::on_global_remove,
      };
      registry_ = wl_display_get_registry(display_);
      wl_registry_add_listener(registry_, &kRegistry, this);
      static constexpr wl_callback_listener kSynced = {
          .done = [](void* data, wl_callback* callback, std::uint32_t) {
            auto* self = static_cast<NightLightService*>(data);
            wl_callback_destroy(callback);
            self->sync_ = nullptr;
            if (self->manager_ == nullptr) {
              kLog.info("this compositor cannot change colour temperature (no wlr-gamma-control): night light is off");
            }
          },
      };
      sync_ = wl_display_sync(display_);
      wl_callback_add_listener(sync_, &kSynced, this);
      wl_display_flush(display_);
    }

    for (const char* key : {"nightlight.enabled", "nightlight.force"}) {
      connections_.push_back(config_.connect(key, [this] {
        apply();
        signal_toggled_.emit(); // OSD-04: the explicit toggles.
      }));
    }
    for (const char* key :
         {"nightlight.temperature_day", "nightlight.temperature_night", "location.custom_schedule", "location.sunset",
          "location.sunrise", "location.latitude", "location.longitude"}) {
      connections_.push_back(config_.connect(key, [this] { apply(); }));
    }
  }

  NightLightService::~NightLightService() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    schedule_timer_.disconnect();
    ramp_timer_.disconnect();
    release();
    if (manager_ != nullptr) {
      zwlr_gamma_control_manager_v1_destroy(manager_);
    }
    if (sync_ != nullptr) {
      wl_callback_destroy(sync_);
    }
    if (registry_ != nullptr) {
      wl_registry_destroy(registry_);
    }
    if (display_ != nullptr) {
      wl_display_flush(display_);
    }
  }

  void NightLightService::on_global(
      void* data, wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t /*version*/
  ) {
    auto* self = static_cast<NightLightService*>(data);
    if (std::strcmp(interface, zwlr_gamma_control_manager_v1_interface.name) != 0 || self->manager_ != nullptr) {
      return;
    }
    self->manager_name_ = name;
    self->manager_ = static_cast<zwlr_gamma_control_manager_v1*>(
        wl_registry_bind(registry, name, &zwlr_gamma_control_manager_v1_interface, 1)
    );
    kLog.debug("wlr-gamma-control available");
    self->apply();
  }

  void NightLightService::on_global_remove(void* data, wl_registry*, std::uint32_t name) {
    auto* self = static_cast<NightLightService*>(data);
    if (self->manager_ == nullptr || name != self->manager_name_) {
      return;
    }
    self->release();
    zwlr_gamma_control_manager_v1_destroy(self->manager_);
    self->manager_ = nullptr;
    self->apply();
  }

  void NightLightService::set_outputs(std::vector<wl_output*> outputs) {
    outputs_ = std::move(outputs);
    // A vanished output loses its control; a failed one is asked again, as the reference
    // does when outputs change.
    std::erase_if(controls_, [this](const std::unique_ptr<Output>& control) {
      if (control->failed || std::ranges::find(outputs_, control->output) == outputs_.end()) {
        if (control->control != nullptr) {
          zwlr_gamma_control_v1_destroy(control->control);
        }
        return true;
      }
      return false;
    });
    apply();
  }

  bool NightLightService::enabled() const { return config_.snapshot().get_bool("nightlight.enabled"); }

  bool NightLightService::forced() const { return config_.snapshot().get_bool("nightlight.force"); }

  bool NightLightService::night() const {
    const night_light::Schedule plan = schedule();
    return plan.usable()
        && night_light::evaluate(plan, night_light::local_time(std::chrono::system_clock::now())).night;
  }

  night_light::Schedule NightLightService::schedule() const {
    const config::Snapshot& s = config_.snapshot();
    night_light::Schedule plan;
    plan.custom = s.get_bool("location.custom_schedule");
    plan.night_starts = night_light::clock_minutes(s.get_string("location.sunset")).value_or(kDefaultNightStarts);
    plan.day_starts = night_light::clock_minutes(s.get_string("location.sunrise")).value_or(kDefaultDayStarts);
    if (s.is_set("location.latitude") && s.is_set("location.longitude")) {
      plan.latitude = s.get_number("location.latitude");
      plan.longitude = s.get_number("location.longitude");
    }
    return plan;
  }

  night_light::Temperatures NightLightService::temperatures() const {
    const config::Snapshot& s = config_.snapshot();
    const auto day = static_cast<int>(s.get_int("nightlight.temperature_day"));
    const auto night = static_cast<int>(s.get_int("nightlight.temperature_night"));
    const night_light::Temperatures out = night_light::effective_temperatures(day, night);
    if (out.day != day || out.night != night) {
      // NL-04, the reference's rule; Settings keeps the gap itself.
      kLog.warning_once(
          std::format("gap-{}-{}", day, night),
          std::format(
              "the day temperature must lead the night one by {} K (day {} K, night {} K); using day {} K, night {} K",
              night_light::kTemperatureGap, day, night, out.day, out.night
          )
      );
    }
    return out;
  }

  void NightLightService::release() {
    for (const std::unique_ptr<Output>& control : controls_) {
      if (control->control != nullptr) {
        zwlr_gamma_control_v1_destroy(control->control);
      }
    }
    controls_.clear();
    current_.reset();
    if (display_ != nullptr) {
      wl_display_flush(display_);
    }
  }

  void NightLightService::sync_controls() {
    for (wl_output* output : outputs_) {
      if (output == nullptr || std::ranges::any_of(controls_, [output](const std::unique_ptr<Output>& c) {
            return c->output == output;
          })) {
        continue;
      }
      auto control = std::make_unique<Output>();
      control->owner = this;
      control->output = output;
      control->control = zwlr_gamma_control_manager_v1_get_gamma_control(manager_, output);
      zwlr_gamma_control_v1_add_listener(control->control, &Output::kListener, control.get());
      controls_.push_back(std::move(control));
    }
  }

  void NightLightService::upload(Output& output) {
    if (output.control == nullptr || output.size < 2 || !current_) {
      return;
    }
    const std::size_t bytes = 3U * output.size * sizeof(std::uint16_t);
    const int fd = memfd_create("shelly-gamma", MFD_CLOEXEC);
    if (fd < 0) {
      kLog.warning_once("memfd", "cannot make the gamma ramp (memfd_create failed)");
      return;
    }
    if (ftruncate(fd, static_cast<off_t>(bytes)) < 0) {
      ::close(fd);
      return;
    }
    void* mapped = mmap(nullptr, bytes, PROT_WRITE, MAP_SHARED, fd, 0);
    if (mapped == MAP_FAILED) {
      ::close(fd);
      return;
    }
    night_light::fill_ramp(static_cast<std::uint16_t*>(mapped), output.size, night_light::kelvin_to_rgb(*current_));
    munmap(mapped, bytes);
    zwlr_gamma_control_v1_set_gamma(output.control, fd);
    ::close(fd);
  }

  void NightLightService::apply() {
    schedule_timer_.disconnect();
    if (manager_ == nullptr || !enabled()) {
      // Instant: releasing gamma control restores the compositor's own colours (NL-10).
      ramp_timer_.disconnect();
      if (!controls_.empty() || current_) {
        kLog.info("night light off");
      }
      release();
      return;
    }

    const night_light::Schedule plan = schedule();
    const bool force = forced();
    const night_light::Temperatures temps = temperatures();
    const night_light::LocalTime now = night_light::local_time(std::chrono::system_clock::now());
    const night_light::Target target = night_light::target(plan, force, temps, now);
    if (!target.kelvin) {
      // NL-11: no place and no custom times. Force would still have applied.
      kLog.warning_once(
          "no-schedule", "night light has no schedule: set a location (Bar › Widgets › Weather) or custom times"
      );
      ramp_timer_.disconnect();
      release();
      return;
    }

    sync_controls();
    if (target.kelvin != current_) {
      kLog.info(
          "{} K (day {} K, night {} K{}{})", *target.kelvin, temps.day, temps.night, force ? ", forced" : "",
          target.transitioning ? ", fading" : ""
      );
      current_ = target.kelvin;
      for (const std::unique_ptr<Output>& control : controls_) {
        upload(*control);
      }
      wl_display_flush(display_);
    }

    // Inside the fade the target drifts with the clock: follow it at the reference's rate.
    if (target.transitioning) {
      if (!ramp_timer_.connected()) {
        ramp_timer_ = Glib::signal_timeout().connect(
            [this] {
              apply();
              return ramp_timer_.connected();
            },
            static_cast<unsigned>(night_light::tick_interval_ms(temps))
        );
      }
    } else {
      ramp_timer_.disconnect();
    }

    // The next boundary, or a minute: clock changes and suspends are noticed.
    if (!force && plan.usable()) {
      const night_light::Phase phase = night_light::evaluate(plan, now);
      const std::int64_t delay = std::min(phase.until_boundary_ms, night_light::kRecheckMs);
      schedule_timer_ = Glib::signal_timeout().connect(
          [this] {
            apply();
            return false;
          },
          static_cast<unsigned>(std::max<std::int64_t>(delay, 1000))
      );
    }
  }

} // namespace shelly::services
