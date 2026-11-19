#include "compositor/output_power.hpp"

#include "core/log.hpp"
#include "wlr-output-power-management-unstable-v1-client-protocol.h"

#include <algorithm>
#include <cstring>
#include <wayland-client.h>

namespace shelly::compositor {

  namespace {

    constexpr log::Domain kLog{"outputs"};

  } // namespace

  struct OutputPower::Output {
    OutputPower* owner = nullptr;
    std::uint32_t name = 0;
    wl_output* output = nullptr;
    zwlr_output_power_v1* control = nullptr;

    static void on_mode(void*, zwlr_output_power_v1*, std::uint32_t) {}

    // Another client holds this output, it cannot be powered down, or it went.
    static void on_failed(void* data, zwlr_output_power_v1*) {
      auto* self = static_cast<Output*>(data);
      kLog.debug("the compositor will not let Shelly power output {} on or off", self->name);
      zwlr_output_power_v1_destroy(self->control);
      self->control = nullptr;
    }

    static constexpr zwlr_output_power_v1_listener kListener = {
        .mode = &on_mode,
        .failed = &on_failed,
    };
  };

  OutputPower::OutputPower(wl_display* display) : display_(display) {
    if (display_ == nullptr) {
      return;
    }
    static constexpr wl_registry_listener kRegistry = {
        .global = &OutputPower::on_global,
        .global_remove = &OutputPower::on_global_remove,
    };
    registry_ = wl_display_get_registry(display_);
    wl_registry_add_listener(registry_, &kRegistry, this);
  }

  OutputPower::~OutputPower() {
    for (const std::unique_ptr<Output>& output : outputs_) {
      release(*output);
    }
    outputs_.clear();
    if (manager_ != nullptr) {
      zwlr_output_power_manager_v1_destroy(manager_);
    }
    if (registry_ != nullptr) {
      wl_registry_destroy(registry_);
    }
    if (display_ != nullptr) {
      wl_display_flush(display_);
    }
  }

  void OutputPower::on_global(
      void* data, wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t /*version*/
  ) {
    auto* self = static_cast<OutputPower*>(data);
    if (std::strcmp(interface, zwlr_output_power_manager_v1_interface.name) == 0 && self->manager_ == nullptr) {
      self->manager_name_ = name;
      self->manager_ = static_cast<zwlr_output_power_manager_v1*>(
          wl_registry_bind(registry, name, &zwlr_output_power_manager_v1_interface, 1)
      );
      kLog.debug("wlr-output-power-management available");
      self->signal_changed_.emit();
      return;
    }
    if (std::strcmp(interface, wl_output_interface.name) == 0) {
      auto output = std::make_unique<Output>();
      output->owner = self;
      output->name = name;
      output->output = static_cast<wl_output*>(wl_registry_bind(registry, name, &wl_output_interface, 1));
      self->outputs_.push_back(std::move(output));
    }
  }

  void OutputPower::on_global_remove(void* data, wl_registry*, std::uint32_t name) {
    auto* self = static_cast<OutputPower*>(data);
    if (self->manager_ != nullptr && name == self->manager_name_) {
      for (const std::unique_ptr<Output>& output : self->outputs_) {
        if (output->control != nullptr) {
          zwlr_output_power_v1_destroy(output->control);
          output->control = nullptr;
        }
      }
      zwlr_output_power_manager_v1_destroy(self->manager_);
      self->manager_ = nullptr;
      self->signal_changed_.emit();
      return;
    }
    const auto found =
        std::ranges::find(self->outputs_, name, [](const std::unique_ptr<Output>& output) { return output->name; });
    if (found != self->outputs_.end()) {
      self->release(**found);
      self->outputs_.erase(found);
    }
  }

  void OutputPower::release(Output& output) {
    if (output.control != nullptr) {
      zwlr_output_power_v1_destroy(output.control);
      output.control = nullptr;
    }
    if (output.output != nullptr) {
      wl_output_destroy(output.output);
      output.output = nullptr;
    }
  }

  void OutputPower::set_all(bool on) {
    if (manager_ == nullptr) {
      return;
    }
    const std::uint32_t mode = on ? ZWLR_OUTPUT_POWER_V1_MODE_ON : ZWLR_OUTPUT_POWER_V1_MODE_OFF;
    for (const std::unique_ptr<Output>& output : outputs_) {
      if (output->control == nullptr) {
        output->control = zwlr_output_power_manager_v1_get_output_power(manager_, output->output);
        zwlr_output_power_v1_add_listener(output->control, &Output::kListener, output.get());
      }
      zwlr_output_power_v1_set_mode(output->control, mode);
    }
    if (on) {
      // Requests run in order: the mode is set before the control goes, and the output
      // keeps it. Holding no control lets another client have one.
      for (const std::unique_ptr<Output>& output : outputs_) {
        if (output->control != nullptr) {
          zwlr_output_power_v1_destroy(output->control);
          output->control = nullptr;
        }
      }
    }
    wl_display_flush(display_);
  }

} // namespace shelly::compositor
