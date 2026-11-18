#pragma once

#include <cstdint>
#include <memory>
#include <sigc++/signal.h>
#include <vector>

struct wl_display;
struct wl_registry;
struct zwlr_foreign_toplevel_manager_v1;
struct zwlr_foreign_toplevel_handle_v1;

namespace shelly::compositor {

  // Whether any window is fullscreen, for the slideshow's "pause while a window is
  // fullscreen" (WALL-02; docs/parity/wallpaper.md, point 13). As in the reference it reads
  // wlr-foreign-toplevel-management, whatever the compositor's own IPC offers, and has no
  // effect where the protocol is missing.
  //
  // The protocol is bound on GDK's connection (ARCH-21) only while someone asks for it
  // (set_active), so a shell that does not need it does not wake for every window title
  // change (NFR-02).
  class FullscreenWatch {
  public:
    // `display` is GDK's wl_display; null gives a watch that never reports anything.
    explicit FullscreenWatch(wl_display* display);
    ~FullscreenWatch();
    FullscreenWatch(const FullscreenWatch&) = delete;
    FullscreenWatch& operator=(const FullscreenWatch&) = delete;

    // Starts or stops following the windows.
    void set_active(bool active);

    // True while active and some window is fullscreen.
    [[nodiscard]] bool any_fullscreen() const { return any_fullscreen_; }

    // Emitted when any_fullscreen() changes.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    struct Toplevel;

    static void
    on_global(void* data, wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t version);
    static void on_global_remove(void* data, wl_registry* registry, std::uint32_t name);
    static void
    on_toplevel(void* data, zwlr_foreign_toplevel_manager_v1* manager, zwlr_foreign_toplevel_handle_v1* handle);
    static void on_finished(void* data, zwlr_foreign_toplevel_manager_v1* manager);

    void bind();
    void stop();
    void drop_toplevels();
    void refresh();
    void forget(Toplevel* toplevel);

    wl_display* display_ = nullptr;
    wl_registry* registry_ = nullptr;
    std::uint32_t global_name_ = 0;
    std::uint32_t global_version_ = 0;
    zwlr_foreign_toplevel_manager_v1* manager_ = nullptr;
    bool stopping_ = false; // stop sent, waiting for finished.
    bool active_ = false;
    bool any_fullscreen_ = false;
    std::vector<std::unique_ptr<Toplevel>> toplevels_;
    sigc::signal<void()> signal_changed_;
  };

} // namespace shelly::compositor
