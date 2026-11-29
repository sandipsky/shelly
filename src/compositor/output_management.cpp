#include "compositor/output_management.hpp"

#include "core/log.hpp"
#include "wlr-output-management-unstable-v1-client-protocol.h"

#include <algorithm>
#include <cstring>
#include <glibmm/main.h>
#include <wayland-client.h>

namespace shelly::compositor {

  namespace {

    constexpr log::Domain kLog{"outputs"};

    // Version 3 brings release requests for heads and modes; 4 is the newest we know.
    constexpr std::uint32_t kMinVersion = 1;
    constexpr std::uint32_t kMaxVersion = 4;
    constexpr std::uint32_t kReleaseVersion = 3;

    // A configuration built on a stale serial is cancelled; it is retried once with the
    // newer serial the compositor has sent meanwhile.
    constexpr int kAttempts = 2;

    // How long after a head's or mode's last report the list is published when the
    // manager's "done" does not come (D275). Long enough for the rest of a batch that
    // arrives in pieces; short enough that a control showing the rate follows at once.
    constexpr unsigned kDoneGraceMs = 100;

  } // namespace

  struct OutputManagement::Mode {
    OutputManagement* owner = nullptr;
    Head* head = nullptr;
    zwlr_output_mode_v1* handle = nullptr;
    OutputMode mode;

    static void on_size(void* data, zwlr_output_mode_v1*, std::int32_t width, std::int32_t height) {
      auto* self = static_cast<Mode*>(data);
      self->mode.width = width;
      self->mode.height = height;
      self->owner->touched();
    }
    static void on_refresh(void* data, zwlr_output_mode_v1*, std::int32_t refresh) {
      auto* self = static_cast<Mode*>(data);
      self->mode.refresh_mhz = refresh;
      self->owner->touched();
    }
    static void on_preferred(void* data, zwlr_output_mode_v1*) {
      auto* self = static_cast<Mode*>(data);
      self->mode.preferred = true;
      self->owner->touched();
    }
    static void on_finished(void* data, zwlr_output_mode_v1*);

    static constexpr zwlr_output_mode_v1_listener kListener = {
        .size = &on_size,
        .refresh = &on_refresh,
        .preferred = &on_preferred,
        .finished = &on_finished,
    };
  };

  struct OutputManagement::Head {
    OutputManagement* owner = nullptr;
    zwlr_output_head_v1* handle = nullptr;
    std::string name;
    bool enabled = false;
    Mode* current = nullptr;
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t transform = 0;
    wl_fixed_t scale = wl_fixed_from_int(1);
    std::vector<std::unique_ptr<Mode>> modes;

    static void on_name(void* data, zwlr_output_head_v1*, const char* name) {
      auto* self = static_cast<Head*>(data);
      self->name = name != nullptr ? name : "";
      self->owner->touched();
    }
    static void on_description(void*, zwlr_output_head_v1*, const char*) {}
    static void on_physical_size(void*, zwlr_output_head_v1*, std::int32_t, std::int32_t) {}
    static void on_mode(void* data, zwlr_output_head_v1*, zwlr_output_mode_v1* handle) {
      auto* self = static_cast<Head*>(data);
      auto mode = std::make_unique<Mode>();
      mode->owner = self->owner;
      mode->head = self;
      mode->handle = handle;
      zwlr_output_mode_v1_add_listener(handle, &Mode::kListener, mode.get());
      self->modes.push_back(std::move(mode));
      self->owner->touched();
    }
    static void on_enabled(void* data, zwlr_output_head_v1*, std::int32_t enabled) {
      auto* self = static_cast<Head*>(data);
      self->enabled = enabled != 0;
      if (!self->enabled) {
        self->current = nullptr;
      }
      self->owner->touched();
    }
    static void on_current_mode(void* data, zwlr_output_head_v1*, zwlr_output_mode_v1* handle) {
      auto* self = static_cast<Head*>(data);
      self->current = nullptr;
      for (const std::unique_ptr<Mode>& mode : self->modes) {
        if (mode->handle == handle) {
          self->current = mode.get();
        }
      }
      self->owner->touched();
    }
    static void on_position(void* data, zwlr_output_head_v1*, std::int32_t x, std::int32_t y) {
      auto* self = static_cast<Head*>(data);
      self->x = x;
      self->y = y;
    }
    static void on_transform(void* data, zwlr_output_head_v1*, std::int32_t transform) {
      auto* self = static_cast<Head*>(data);
      self->transform = transform;
      self->owner->touched();
    }
    static void on_scale(void* data, zwlr_output_head_v1*, wl_fixed_t scale) {
      static_cast<Head*>(data)->scale = scale;
    }
    static void on_finished(void* data, zwlr_output_head_v1*) {
      auto* self = static_cast<Head*>(data);
      OutputManagement* owner = self->owner;
      owner->destroy_head(*self);
      owner->touched();
    }
    static void on_make(void*, zwlr_output_head_v1*, const char*) {}
    static void on_model(void*, zwlr_output_head_v1*, const char*) {}
    static void on_serial_number(void*, zwlr_output_head_v1*, const char*) {}
    static void on_adaptive_sync(void*, zwlr_output_head_v1*, std::uint32_t) {}

    static constexpr zwlr_output_head_v1_listener kListener = {
        .name = &on_name,
        .description = &on_description,
        .physical_size = &on_physical_size,
        .mode = &on_mode,
        .enabled = &on_enabled,
        .current_mode = &on_current_mode,
        .position = &on_position,
        .transform = &on_transform,
        .scale = &on_scale,
        .finished = &on_finished,
        .make = &on_make,
        .model = &on_model,
        .serial_number = &on_serial_number,
        .adaptive_sync = &on_adaptive_sync,
    };
  };

  void OutputManagement::Mode::on_finished(void* data, zwlr_output_mode_v1*) {
    auto* self = static_cast<Mode*>(data);
    Head* head = self->head;
    if (head->current == self) {
      head->current = nullptr;
    }
    if (self->owner->version_ >= kReleaseVersion) {
      zwlr_output_mode_v1_release(self->handle);
    } else {
      zwlr_output_mode_v1_destroy(self->handle);
    }
    OutputManagement* owner = self->owner;
    std::erase_if(head->modes, [self](const std::unique_ptr<Mode>& mode) { return mode.get() == self; });
    owner->touched();
  }

  // One configuration on its way to the compositor.
  struct OutputManagement::Configuration {
    OutputManagement* owner = nullptr;
    zwlr_output_configuration_v1* handle = nullptr;
    std::string output;
    std::size_t mode = 0;
    int attempt = 0;

    static void finish(void* data, const char* outcome) {
      auto* self = static_cast<Configuration*>(data);
      OutputManagement* owner = self->owner;
      const std::string output = self->output;
      const std::size_t mode = self->mode;
      const int attempt = self->attempt;
      zwlr_output_configuration_v1_destroy(self->handle);
      std::erase_if(owner->configurations_, [self](const std::unique_ptr<Configuration>& configuration) {
        return configuration.get() == self;
      });
      if (std::strcmp(outcome, "cancelled") == 0 && attempt + 1 < kAttempts) {
        owner->apply(output, mode, attempt + 1);
        return;
      }
      if (std::strcmp(outcome, "succeeded") != 0) {
        kLog.warning("the compositor {} the mode change on {}", outcome, output);
        // Show the real state again.
        owner->signal_changed_.emit();
        return;
      }
      // The change is made: what the heads reported on the way counts now, whether or not
      // the compositor closed it with a "done" (D275).
      owner->publish();
    }
    static void on_succeeded(void* data, zwlr_output_configuration_v1*) { finish(data, "succeeded"); }
    static void on_failed(void* data, zwlr_output_configuration_v1*) { finish(data, "refused"); }
    static void on_cancelled(void* data, zwlr_output_configuration_v1*) { finish(data, "cancelled"); }

    static constexpr zwlr_output_configuration_v1_listener kListener = {
        .succeeded = &on_succeeded,
        .failed = &on_failed,
        .cancelled = &on_cancelled,
    };
  };

  struct OutputManagement::ManagerEvents {
    static void on_head(void* data, zwlr_output_manager_v1*, zwlr_output_head_v1* handle) {
      static_cast<OutputManagement*>(data)->attach_head(handle);
    }
    static void on_done(void* data, zwlr_output_manager_v1*, std::uint32_t serial) {
      static_cast<OutputManagement*>(data)->finish_batch(serial);
    }
    static void on_finished(void* data, zwlr_output_manager_v1*) {
      static_cast<OutputManagement*>(data)->drop_manager();
    }

    static constexpr zwlr_output_manager_v1_listener kListener = {
        .head = &on_head,
        .done = &on_done,
        .finished = &on_finished,
    };
  };

  namespace {

    power_mode::Panel to_panel(const Output& output) {
      power_mode::Panel panel;
      panel.name = output.name;
      panel.enabled = output.enabled;
      for (std::size_t i = 0; i < output.modes.size(); ++i) {
        const OutputMode& mode = output.modes[i];
        panel.modes.push_back({mode.width, mode.height, mode.refresh_mhz});
        if (mode.preferred && !panel.preferred) {
          panel.preferred = i;
        }
      }
      if (output.current >= 0 && static_cast<std::size_t>(output.current) < output.modes.size()) {
        panel.current = static_cast<std::size_t>(output.current);
      }
      return panel;
    }

  } // namespace

  std::optional<power_mode::Panel> builtin_panel(const std::vector<Output>& outputs) {
    const Output* found = nullptr;
    for (const Output& output : outputs) {
      if (!power_mode::is_builtin(output.name)) {
        continue;
      }
      if (output.enabled) {
        return to_panel(output);
      }
      if (found == nullptr) {
        found = &output;
      }
    }
    return found != nullptr ? std::optional{to_panel(*found)} : std::nullopt;
  }

  OutputManagement::OutputManagement(wl_display* display) : display_(display) {
    if (display_ == nullptr) {
      return;
    }
    static constexpr wl_registry_listener kRegistry = {
        .global = &OutputManagement::on_global,
        .global_remove = &OutputManagement::on_global_remove,
    };
    registry_ = wl_display_get_registry(display_);
    wl_registry_add_listener(registry_, &kRegistry, this);
  }

  OutputManagement::~OutputManagement() {
    grace_.disconnect();
    for (const std::unique_ptr<Configuration>& configuration : configurations_) {
      zwlr_output_configuration_v1_destroy(configuration->handle);
    }
    configurations_.clear();
    while (!heads_.empty()) {
      destroy_head(*heads_.front());
    }
    if (manager_ != nullptr) {
      zwlr_output_manager_v1_destroy(manager_);
    }
    if (registry_ != nullptr) {
      wl_registry_destroy(registry_);
    }
    if (display_ != nullptr) {
      wl_display_flush(display_);
    }
  }

  bool OutputManagement::available() const { return manager_ != nullptr; }

  void OutputManagement::on_global(
      void* data, wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t version
  ) {
    auto* self = static_cast<OutputManagement*>(data);
    if (std::strcmp(interface, zwlr_output_manager_v1_interface.name) != 0
        || self->manager_ != nullptr
        || version < kMinVersion) {
      return;
    }
    self->version_ = std::min(version, kMaxVersion);
    self->manager_name_ = name;
    self->manager_ = static_cast<zwlr_output_manager_v1*>(
        wl_registry_bind(registry, name, &zwlr_output_manager_v1_interface, self->version_)
    );
    zwlr_output_manager_v1_add_listener(self->manager_, &ManagerEvents::kListener, self);
    kLog.debug("wlr-output-management version {}", self->version_);
  }

  void OutputManagement::on_global_remove(void* data, wl_registry*, std::uint32_t name) {
    auto* self = static_cast<OutputManagement*>(data);
    if (self->manager_ != nullptr && name == self->manager_name_) {
      self->drop_manager();
    }
  }

  void OutputManagement::destroy_head(Head& head) {
    for (const std::unique_ptr<Mode>& mode : head.modes) {
      if (version_ >= kReleaseVersion) {
        zwlr_output_mode_v1_release(mode->handle);
      } else {
        zwlr_output_mode_v1_destroy(mode->handle);
      }
    }
    head.modes.clear();
    if (version_ >= kReleaseVersion) {
      zwlr_output_head_v1_release(head.handle);
    } else {
      zwlr_output_head_v1_destroy(head.handle);
    }
    std::erase_if(heads_, [&head](const std::unique_ptr<Head>& entry) { return entry.get() == &head; });
  }

  void OutputManagement::touched() {
    grace_.disconnect();
    grace_ = Glib::signal_timeout().connect(
        [this] {
          kLog.debug("the compositor reported a change without its \"done\"; taking it as it stands");
          publish();
          return false;
        },
        kDoneGraceMs
    );
  }

  // The manager's "done", or what stands in for it: a consistent picture of every head.
  void OutputManagement::publish() {
    std::vector<Output> outputs;
    for (const std::unique_ptr<Head>& head : heads_) {
      Output output;
      output.name = head->name;
      output.enabled = head->enabled;
      output.transform = head->transform;
      for (std::size_t i = 0; i < head->modes.size(); ++i) {
        output.modes.push_back(head->modes[i]->mode);
        if (head->modes[i].get() == head->current) {
          output.current = static_cast<std::ptrdiff_t>(i);
        }
      }
      outputs.push_back(std::move(output));
    }
    if (outputs == outputs_) {
      return;
    }
    outputs_ = std::move(outputs);
    if (log::verbose()) {
      for (const Output& output : outputs_) {
        if (output.current >= 0) {
          const OutputMode& mode = output.modes[static_cast<std::size_t>(output.current)];
          kLog.debug("{}: {}x{} at {:.2f} Hz", output.name, mode.width, mode.height, mode.refresh_mhz / 1000.0);
        } else {
          kLog.debug("{}: {}", output.name, output.enabled ? "on, without a listed mode" : "off");
        }
      }
    }
    signal_changed_.emit();
  }

  void OutputManagement::set_mode(const std::string& output, std::size_t mode) { apply(output, mode, 0); }

  void OutputManagement::apply(const std::string& output, std::size_t mode, int attempt) {
    if (manager_ == nullptr) {
      return;
    }
    const auto target =
        std::ranges::find_if(heads_, [&output](const std::unique_ptr<Head>& head) { return head->name == output; });
    if (target == heads_.end() || !(*target)->enabled || mode >= (*target)->modes.size()) {
      return;
    }

    auto configuration = std::make_unique<Configuration>();
    configuration->owner = this;
    configuration->output = output;
    configuration->mode = mode;
    configuration->attempt = attempt;
    configuration->handle = zwlr_output_manager_v1_create_configuration(manager_, serial_);
    zwlr_output_configuration_v1_add_listener(configuration->handle, &Configuration::kListener, configuration.get());

    // Every head must be named, enabled or disabled; an enabled one restates what it has,
    // so only the target changes.
    for (const std::unique_ptr<Head>& head : heads_) {
      if (!head->enabled) {
        zwlr_output_configuration_v1_disable_head(configuration->handle, head->handle);
        continue;
      }
      zwlr_output_configuration_head_v1* settings =
          zwlr_output_configuration_v1_enable_head(configuration->handle, head->handle);
      Mode* wanted = head.get() == target->get() ? head->modes[mode].get() : head->current;
      if (wanted != nullptr) {
        zwlr_output_configuration_head_v1_set_mode(settings, wanted->handle);
      }
      zwlr_output_configuration_head_v1_set_position(settings, head->x, head->y);
      zwlr_output_configuration_head_v1_set_transform(settings, head->transform);
      zwlr_output_configuration_head_v1_set_scale(settings, head->scale);
      // The configuration head lives as long as the configuration; nothing to keep.
    }
    zwlr_output_configuration_v1_apply(configuration->handle);
    wl_display_flush(display_);
    configurations_.push_back(std::move(configuration));
  }

  void OutputManagement::attach_head(zwlr_output_head_v1* handle) {
    auto head = std::make_unique<Head>();
    head->owner = this;
    head->handle = handle;
    zwlr_output_head_v1_add_listener(handle, &Head::kListener, head.get());
    heads_.push_back(std::move(head));
  }

  void OutputManagement::finish_batch(std::uint32_t serial) {
    grace_.disconnect(); // Closed as it should be.
    serial_ = serial;
    kLog.debug("done (serial {})", serial);
    publish();
  }

  // The compositor withdrew the manager: no outputs to offer any more.
  void OutputManagement::drop_manager() {
    while (!heads_.empty()) {
      destroy_head(*heads_.front());
    }
    if (manager_ != nullptr) {
      zwlr_output_manager_v1_destroy(manager_);
      manager_ = nullptr;
    }
    grace_.disconnect();
    publish();
  }

} // namespace shelly::compositor
