// The shared-memory capture follows Noctalia v5.5.0's src/capture/screencopy_capture.cpp.
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.

#include "services/screen_capture.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/serial_worker.hpp"

#include <algorithm>
#include <cstring>
#include <glib.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include <wlr-screencopy-unstable-v1-client-protocol.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"capture"};
    constexpr std::uint32_t kMostVersion = 3;

  } // namespace

  struct ScreenCapture::Frame {
    ScreenCapture* owner = nullptr;
    zwlr_screencopy_frame_v1* frame = nullptr;
    wl_shm_pool* pool = nullptr;
    wl_buffer* buffer = nullptr;
    void* mapped = MAP_FAILED;
    std::size_t size = 0;
    int fd = -1;
    std::uint32_t format = 0;
    int width = 0;
    int height = 0;
    int stride = 0;
    bool have_buffer = false;
    bool copying = false;
    bool y_inverted = false;
    int transform = 0;
    int logical_width = 0;
    int logical_height = 0;
    Done done;

    Frame() = default;
    Frame(const Frame&) = delete;
    Frame& operator=(const Frame&) = delete;
    ~Frame() {
      if (frame != nullptr) {
        zwlr_screencopy_frame_v1_destroy(frame);
      }
      if (buffer != nullptr) {
        wl_buffer_destroy(buffer);
      }
      if (pool != nullptr) {
        wl_shm_pool_destroy(pool);
      }
      if (mapped != MAP_FAILED) {
        ::munmap(mapped, size);
      }
      if (fd >= 0) {
        ::close(fd);
      }
    }
  };

  ScreenCapture::ScreenCapture(wl_display* display) : display_(display), worker_(std::make_unique<SerialWorker>()) {
    if (display_ == nullptr) {
      return;
    }
    static constexpr wl_registry_listener kRegistry = {
        .global = &ScreenCapture::on_global,
        .global_remove = &ScreenCapture::on_global_remove,
    };
    registry_ = wl_display_get_registry(display_);
    wl_registry_add_listener(registry_, &kRegistry, this);
    wl_display_flush(display_);
  }

  ScreenCapture::~ScreenCapture() {
    alive_.reset();
    frames_.clear();
    if (manager_ != nullptr) {
      zwlr_screencopy_manager_v1_destroy(manager_);
    }
    if (shm_ != nullptr) {
      wl_shm_destroy(shm_);
    }
    if (registry_ != nullptr) {
      wl_registry_destroy(registry_);
    }
    worker_.reset();
  }

  void ScreenCapture::on_global(
      void* data, wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t version
  ) {
    auto* self = static_cast<ScreenCapture*>(data);
    if (std::strcmp(interface, zwlr_screencopy_manager_v1_interface.name) == 0 && self->manager_ == nullptr) {
      self->version_ = std::min(version, kMostVersion);
      self->manager_name_ = name;
      self->manager_ = static_cast<zwlr_screencopy_manager_v1*>(
          wl_registry_bind(registry, name, &zwlr_screencopy_manager_v1_interface, self->version_)
      );
    } else if (std::strcmp(interface, wl_shm_interface.name) == 0 && self->shm_ == nullptr) {
      self->shm_ = static_cast<wl_shm*>(wl_registry_bind(registry, name, &wl_shm_interface, 1));
    }
  }

  void ScreenCapture::on_global_remove(void* data, wl_registry*, std::uint32_t name) {
    auto* self = static_cast<ScreenCapture*>(data);
    if (self->manager_ != nullptr && name == self->manager_name_) {
      self->frames_.clear();
      zwlr_screencopy_manager_v1_destroy(self->manager_);
      self->manager_ = nullptr;
    }
  }

  void ScreenCapture::capture(wl_output* output, int transform, int logical_width, int logical_height, Done done) {
    if (!available() || output == nullptr) {
      done(nullptr);
      return;
    }
    static constexpr zwlr_screencopy_frame_v1_listener kFrame = {
        .buffer =
            [](void* data, zwlr_screencopy_frame_v1*, std::uint32_t format, std::uint32_t width, std::uint32_t height,
               std::uint32_t stride) {
              auto* frame = static_cast<Frame*>(data);
              frame->format = format;
              frame->width = static_cast<int>(width);
              frame->height = static_cast<int>(height);
              frame->stride = static_cast<int>(stride);
              frame->have_buffer = true;
              if (frame->owner->version_ < 3) {
                frame->owner->issue_copy(*frame); // No buffer_done before version 3.
              }
            },
        .flags = [](
                     void* data, zwlr_screencopy_frame_v1*, std::uint32_t flags
                 ) { static_cast<Frame*>(data)->y_inverted = (flags & ZWLR_SCREENCOPY_FRAME_V1_FLAGS_Y_INVERT) != 0; },
        .ready =
            [](void* data, zwlr_screencopy_frame_v1*, std::uint32_t, std::uint32_t, std::uint32_t) {
              auto* frame = static_cast<Frame*>(data);
              ScreenCapture* self = frame->owner;
              // The pixels leave shared memory at once; the Wayland objects go with the frame.
              std::vector<std::uint8_t> bytes(
                  static_cast<const std::uint8_t*>(frame->mapped),
                  static_cast<const std::uint8_t*>(frame->mapped) + frame->size
              );
              Done finished = std::move(frame->done);
              const int width = frame->width;
              const int height = frame->height;
              const int stride = frame->stride;
              const std::uint32_t format = frame->format;
              const bool inverted = frame->y_inverted;
              const int rotation = frame->transform;
              const int seen_width = frame->logical_width;
              const int seen_height = frame->logical_height;
              std::erase_if(self->frames_, [frame](const std::unique_ptr<Frame>& entry) {
                return entry.get() == frame;
              });

              GMainContext* context = g_main_context_default();
              std::weak_ptr<int> alive = self->alive_;
              self->worker_->post([=, bytes = std::move(bytes), finished = std::move(finished)]() mutable {
                std::optional<lock::Image> converted =
                    lock::convert_capture(bytes.data(), width, height, stride, format, inverted);
                Image image;
                if (converted) {
                  lock::orient_capture(*converted, rotation, seen_width, seen_height);
                  image = std::make_shared<const lock::Image>(std::move(*converted));
                } else {
                  kLog.warning("unsupported capture layout (format {:#x}, stride {}, width {})", format, stride, width);
                }
                post_to_main_context(context, [alive, image = std::move(image), finished = std::move(finished)] {
                  if (!alive.expired() && finished) {
                    finished(image);
                  }
                });
              });
            },
        .failed =
            [](void* data, zwlr_screencopy_frame_v1*) {
              auto* frame = static_cast<Frame*>(data);
              kLog.debug("the compositor refused a capture");
              frame->owner->finish(*frame, nullptr);
            },
        .damage = [](void*, zwlr_screencopy_frame_v1*, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) {},
        .linux_dmabuf = [](void*, zwlr_screencopy_frame_v1*, std::uint32_t, std::uint32_t, std::uint32_t) {},
        .buffer_done =
            [](void* data, zwlr_screencopy_frame_v1*) {
              auto* frame = static_cast<Frame*>(data);
              frame->owner->issue_copy(*frame);
            },
    };
    auto frame = std::make_unique<Frame>();
    frame->owner = this;
    frame->transform = transform;
    frame->logical_width = logical_width;
    frame->logical_height = logical_height;
    frame->done = std::move(done);
    frame->frame = zwlr_screencopy_manager_v1_capture_output(manager_, 0, output);
    zwlr_screencopy_frame_v1_add_listener(frame->frame, &kFrame, frame.get());
    frames_.push_back(std::move(frame));
    wl_display_flush(display_);
  }

  void ScreenCapture::issue_copy(Frame& frame) {
    if (frame.copying) {
      return;
    }
    if (!frame.have_buffer || frame.width <= 0 || frame.height <= 0 || frame.stride <= 0) {
      kLog.debug("the compositor offers no shared-memory buffer for a capture");
      finish(frame, nullptr);
      return;
    }
    frame.copying = true;
    frame.size = static_cast<std::size_t>(frame.stride) * static_cast<std::size_t>(frame.height);
    frame.fd = ::memfd_create("shelly-capture", MFD_CLOEXEC);
    if (frame.fd < 0 || ::ftruncate(frame.fd, static_cast<off_t>(frame.size)) != 0) {
      finish(frame, nullptr);
      return;
    }
    frame.mapped = ::mmap(nullptr, frame.size, PROT_READ | PROT_WRITE, MAP_SHARED, frame.fd, 0);
    if (frame.mapped == MAP_FAILED) {
      finish(frame, nullptr);
      return;
    }
    frame.pool = wl_shm_create_pool(shm_, frame.fd, static_cast<std::int32_t>(frame.size));
    frame.buffer = wl_shm_pool_create_buffer(frame.pool, 0, frame.width, frame.height, frame.stride, frame.format);
    zwlr_screencopy_frame_v1_copy(frame.frame, frame.buffer);
    wl_display_flush(display_);
  }

  void ScreenCapture::finish(Frame& frame, Image image) {
    Done done = std::move(frame.done);
    Frame* target = &frame;
    std::erase_if(frames_, [target](const std::unique_ptr<Frame>& entry) { return entry.get() == target; });
    if (done) {
      done(std::move(image));
    }
  }

  void ScreenCapture::cancel_all() {
    frames_.clear();
    // Conversions on the worker still post back; their callbacks were moved out of the
    // frames, so a new generation is needed to drop them.
    alive_ = std::make_shared<int>(0);
  }

} // namespace shelly::services
