#include "compositor/fullscreen_watch.hpp"

#include "core/log.hpp"
#include "wlr-foreign-toplevel-management-unstable-v1-client-protocol.h"

#include <algorithm>
#include <cstring>
#include <wayland-client.h>

namespace shelly::compositor {

  namespace {

    constexpr log::Domain kLog{"compositor"};

    // The fullscreen state exists from version 2.
    constexpr std::uint32_t kVersion = 3;

  } // namespace

  struct FullscreenWatch::Toplevel {
    FullscreenWatch* watch = nullptr;
    zwlr_foreign_toplevel_handle_v1* handle = nullptr;
    bool pending = false; // From the last state event; applied on done.
    bool fullscreen = false;
  };

  FullscreenWatch::FullscreenWatch(wl_display* display) : display_(display) {
    if (display_ == nullptr) {
      return;
    }
    static const wl_registry_listener kRegistry = {
        .global = &FullscreenWatch::on_global,
        .global_remove = &FullscreenWatch::on_global_remove,
    };
    registry_ = wl_display_get_registry(display_);
    wl_registry_add_listener(registry_, &kRegistry, this);
  }

  FullscreenWatch::~FullscreenWatch() {
    drop_toplevels();
    if (manager_ != nullptr) {
      zwlr_foreign_toplevel_manager_v1_destroy(manager_);
    }
    if (registry_ != nullptr) {
      wl_registry_destroy(registry_);
    }
  }

  void FullscreenWatch::set_active(bool active) {
    if (active == active_) {
      return;
    }
    active_ = active;
    if (active_) {
      bind();
    } else {
      stop();
    }
    refresh();
  }

  void FullscreenWatch::on_global(
      void* data, wl_registry*, std::uint32_t name, const char* interface, std::uint32_t version
  ) {
    auto* self = static_cast<FullscreenWatch*>(data);
    if (std::strcmp(interface, zwlr_foreign_toplevel_manager_v1_interface.name) == 0 && self->global_name_ == 0) {
      self->global_name_ = name;
      self->global_version_ = version;
      if (self->active_) {
        self->bind();
      }
    }
  }

  void FullscreenWatch::on_global_remove(void* data, wl_registry*, std::uint32_t name) {
    auto* self = static_cast<FullscreenWatch*>(data);
    if (name != self->global_name_) {
      return;
    }
    self->global_name_ = 0;
    self->drop_toplevels();
    if (self->manager_ != nullptr) {
      zwlr_foreign_toplevel_manager_v1_destroy(self->manager_);
      self->manager_ = nullptr;
    }
    self->stopping_ = false;
    self->refresh();
  }

  void FullscreenWatch::bind() {
    if (registry_ == nullptr || global_name_ == 0 || manager_ != nullptr || global_version_ < 2) {
      return;
    }
    static const zwlr_foreign_toplevel_manager_v1_listener kManager = {
        .toplevel = &FullscreenWatch::on_toplevel,
        .finished = &FullscreenWatch::on_finished,
    };
    manager_ = static_cast<zwlr_foreign_toplevel_manager_v1*>(wl_registry_bind(
        registry_, global_name_, &zwlr_foreign_toplevel_manager_v1_interface, std::min(global_version_, kVersion)
    ));
    zwlr_foreign_toplevel_manager_v1_add_listener(manager_, &kManager, this);
    stopping_ = false;
    kLog.debug("following windows for fullscreen state");
  }

  void FullscreenWatch::stop() {
    drop_toplevels();
    if (manager_ != nullptr && !stopping_) {
      // The manager is destroyed when the compositor answers with finished.
      zwlr_foreign_toplevel_manager_v1_stop(manager_);
      stopping_ = true;
      wl_display_flush(display_);
    }
  }

  void
  FullscreenWatch::on_toplevel(void* data, zwlr_foreign_toplevel_manager_v1*, zwlr_foreign_toplevel_handle_v1* handle) {
    auto* self = static_cast<FullscreenWatch*>(data);
    if (self->stopping_ || !self->active_) {
      // Sent before the compositor saw the stop.
      zwlr_foreign_toplevel_handle_v1_destroy(handle);
      return;
    }
    static const zwlr_foreign_toplevel_handle_v1_listener kToplevel = {
        .title = [](void*, zwlr_foreign_toplevel_handle_v1*, const char*) {},
        .app_id = [](void*, zwlr_foreign_toplevel_handle_v1*, const char*) {},
        .output_enter = [](void*, zwlr_foreign_toplevel_handle_v1*, wl_output*) {},
        .output_leave = [](void*, zwlr_foreign_toplevel_handle_v1*, wl_output*) {},
        .state =
            [](void* toplevel_data, zwlr_foreign_toplevel_handle_v1*, wl_array* state) {
              auto* toplevel = static_cast<Toplevel*>(toplevel_data);
              const auto* values = static_cast<const std::uint32_t*>(state->data);
              const std::size_t count = state->size / sizeof(std::uint32_t);
              toplevel->pending =
                  std::find(values, values + count, ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_FULLSCREEN) != values + count;
            },
        .done =
            [](void* toplevel_data, zwlr_foreign_toplevel_handle_v1*) {
              auto* toplevel = static_cast<Toplevel*>(toplevel_data);
              toplevel->fullscreen = toplevel->pending;
              toplevel->watch->refresh();
            },
        .closed =
            [](void* toplevel_data, zwlr_foreign_toplevel_handle_v1*) {
              auto* toplevel = static_cast<Toplevel*>(toplevel_data);
              toplevel->watch->forget(toplevel);
            },
        .parent = [](void*, zwlr_foreign_toplevel_handle_v1*, zwlr_foreign_toplevel_handle_v1*) {},
    };
    auto toplevel = std::make_unique<Toplevel>();
    toplevel->watch = self;
    toplevel->handle = handle;
    zwlr_foreign_toplevel_handle_v1_add_listener(handle, &kToplevel, toplevel.get());
    self->toplevels_.push_back(std::move(toplevel));
  }

  void FullscreenWatch::on_finished(void* data, zwlr_foreign_toplevel_manager_v1*) {
    auto* self = static_cast<FullscreenWatch*>(data);
    self->drop_toplevels();
    if (self->manager_ != nullptr) {
      zwlr_foreign_toplevel_manager_v1_destroy(self->manager_);
      self->manager_ = nullptr;
    }
    self->stopping_ = false;
    // Asked for again while the stop was on its way.
    if (self->active_) {
      self->bind();
    }
    self->refresh();
  }

  void FullscreenWatch::forget(Toplevel* toplevel) {
    zwlr_foreign_toplevel_handle_v1_destroy(toplevel->handle);
    std::erase_if(toplevels_, [toplevel](const std::unique_ptr<Toplevel>& entry) { return entry.get() == toplevel; });
    refresh();
  }

  void FullscreenWatch::drop_toplevels() {
    for (const std::unique_ptr<Toplevel>& toplevel : toplevels_) {
      zwlr_foreign_toplevel_handle_v1_destroy(toplevel->handle);
    }
    toplevels_.clear();
  }

  void FullscreenWatch::refresh() {
    const bool any = active_ && std::ranges::any_of(toplevels_, [](const std::unique_ptr<Toplevel>& toplevel) {
                       return toplevel->fullscreen;
                     });
    if (any != any_fullscreen_) {
      any_fullscreen_ = any;
      kLog.debug("a window is fullscreen: {}", any ? "yes" : "no");
      signal_changed_.emit();
    }
  }

} // namespace shelly::compositor
