#pragma once

#include <cstdint>

struct wl_display;
struct wl_registry;
struct wl_seat;
struct zwp_virtual_keyboard_manager_v1;
struct zwp_virtual_keyboard_v1;
struct xkb_context;
struct xkb_keymap;

namespace shelly::services {

  // The paste chords of clipboard auto-paste (CLW-03; docs/parity/clipboard.md, point 3).
  enum class PasteChord { CtrlV, CtrlShiftV, ShiftInsert };

  // Types a paste chord into the focused window through zwp_virtual_keyboard_v1, as the
  // reference does (src/shell/wayland/virtual_keyboard_service.cpp): a fixed, minimal US
  // keymap is uploaded once, so the user's layout does not matter for the few keys used.
  // Bound on GDK's connection (ARCH-21). Without the protocol, available() is false.
  class VirtualKeyboard {
  public:
    VirtualKeyboard(wl_display* display, wl_seat* seat);
    ~VirtualKeyboard();
    VirtualKeyboard(const VirtualKeyboard&) = delete;
    VirtualKeyboard& operator=(const VirtualKeyboard&) = delete;

    [[nodiscard]] bool available() const { return manager_ != nullptr && seat_ != nullptr; }

    // Presses and releases the chord. False when it could not be typed.
    bool type(PasteChord chord);

  private:
    static void on_global(void* data, wl_registry*, std::uint32_t name, const char* interface, std::uint32_t version);
    static void on_global_remove(void* data, wl_registry*, std::uint32_t name);

    bool ensure_keymap();
    void send_key(std::uint32_t key, bool pressed);
    void send_modifiers(bool ctrl, bool shift);

    wl_display* display_ = nullptr;
    wl_seat* seat_ = nullptr;
    wl_registry* registry_ = nullptr;
    zwp_virtual_keyboard_manager_v1* manager_ = nullptr;
    std::uint32_t manager_name_ = 0;
    zwp_virtual_keyboard_v1* keyboard_ = nullptr;
    xkb_context* context_ = nullptr;
    xkb_keymap* keymap_ = nullptr;
    std::uint32_t ctrl_mask_ = 0;
    std::uint32_t shift_mask_ = 0;
    bool keymap_uploaded_ = false;
  };

} // namespace shelly::services
