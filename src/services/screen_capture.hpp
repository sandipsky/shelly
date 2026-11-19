#pragma once

#include "core/lock.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

struct wl_display;
struct wl_output;
struct wl_registry;
struct wl_shm;
struct zwlr_screencopy_manager_v1;

namespace shelly {
  class SerialWorker;
}

namespace shelly::services {

  // One still image of an output, for the lock screen's transitions and its
  // blurred_desktop background (LOCK-07; docs/parity/lockscreen.md, point 2), through
  // wlr-screencopy. Bound on GDK's connection with a registry of its own (ARCH-21);
  // asynchronous: the frame arrives on the main loop, and the pixels are converted and
  // turned the way the output is seen on a worker (NFR-01). Without the protocol nothing
  // is captured.
  class ScreenCapture {
  public:
    using Image = std::shared_ptr<const lock::Image>;
    using Done = std::function<void(Image)>;

    explicit ScreenCapture(wl_display* display);
    ~ScreenCapture();
    ScreenCapture(const ScreenCapture&) = delete;
    ScreenCapture& operator=(const ScreenCapture&) = delete;

    [[nodiscard]] bool available() const { return manager_ != nullptr && shm_ != nullptr; }

    // Captures `output` without the cursor. `transform` (0 to 7) and the logical size turn
    // the result upright. `done` runs once on the main loop with the image, or null when it
    // could not be taken; never after cancel_all() or the end of this object.
    void capture(wl_output* output, int transform, int logical_width, int logical_height, Done done);

    // Abandons every capture under way.
    void cancel_all();

  private:
    struct Frame;
    static void on_global(void* data, wl_registry*, std::uint32_t name, const char* interface, std::uint32_t version);
    static void on_global_remove(void* data, wl_registry*, std::uint32_t name);

    void issue_copy(Frame& frame);
    void finish(Frame& frame, Image image);

    wl_display* display_ = nullptr;
    wl_registry* registry_ = nullptr;
    zwlr_screencopy_manager_v1* manager_ = nullptr;
    std::uint32_t manager_name_ = 0;
    std::uint32_t version_ = 0;
    wl_shm* shm_ = nullptr;
    std::vector<std::unique_ptr<Frame>> frames_;
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
    std::unique_ptr<SerialWorker> worker_;
  };

} // namespace shelly::services
