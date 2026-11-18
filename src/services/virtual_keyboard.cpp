// Ported from Noctalia v5.5.0, src/shell/wayland/virtual_keyboard_service.cpp.
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.

#include "services/virtual_keyboard.hpp"

#include "core/log.hpp"
#include "virtual-keyboard-unstable-v1-client-protocol.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <linux/input-event-codes.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"clipboard"};

    std::uint32_t modifier_mask(xkb_keymap* keymap, const char* name) {
      const xkb_mod_index_t index = xkb_keymap_mod_get_index(keymap, name);
      return index == XKB_MOD_INVALID || index >= 32 ? 0U : (1U << index);
    }

    std::uint32_t event_time_ms() {
      using namespace std::chrono;
      return static_cast<std::uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
    }

  } // namespace

  VirtualKeyboard::VirtualKeyboard(wl_display* display, wl_seat* seat) : display_(display), seat_(seat) {
    if (display_ == nullptr) {
      return;
    }
    static constexpr wl_registry_listener kRegistry = {
        .global = &VirtualKeyboard::on_global,
        .global_remove = &VirtualKeyboard::on_global_remove,
    };
    registry_ = wl_display_get_registry(display_);
    wl_registry_add_listener(registry_, &kRegistry, this);
  }

  VirtualKeyboard::~VirtualKeyboard() {
    if (keyboard_ != nullptr) {
      zwp_virtual_keyboard_v1_destroy(keyboard_);
    }
    if (manager_ != nullptr) {
      zwp_virtual_keyboard_manager_v1_destroy(manager_);
    }
    if (registry_ != nullptr) {
      wl_registry_destroy(registry_);
    }
    if (keymap_ != nullptr) {
      xkb_keymap_unref(keymap_);
    }
    if (context_ != nullptr) {
      xkb_context_unref(context_);
    }
  }

  void VirtualKeyboard::on_global(
      void* data, wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t
  ) {
    auto* self = static_cast<VirtualKeyboard*>(data);
    if (std::strcmp(interface, zwp_virtual_keyboard_manager_v1_interface.name) != 0 || self->manager_ != nullptr) {
      return;
    }
    self->manager_name_ = name;
    self->manager_ = static_cast<zwp_virtual_keyboard_manager_v1*>(
        wl_registry_bind(registry, name, &zwp_virtual_keyboard_manager_v1_interface, 1)
    );
  }

  void VirtualKeyboard::on_global_remove(void* data, wl_registry*, std::uint32_t name) {
    auto* self = static_cast<VirtualKeyboard*>(data);
    if (self->manager_ == nullptr || name != self->manager_name_) {
      return;
    }
    if (self->keyboard_ != nullptr) {
      zwp_virtual_keyboard_v1_destroy(self->keyboard_);
      self->keyboard_ = nullptr;
    }
    zwp_virtual_keyboard_manager_v1_destroy(self->manager_);
    self->manager_ = nullptr;
    self->keymap_uploaded_ = false;
  }

  bool VirtualKeyboard::ensure_keymap() {
    if (keymap_uploaded_) {
      return true;
    }
    if (keyboard_ == nullptr) {
      keyboard_ = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(manager_, seat_);
    }
    if (context_ == nullptr) {
      context_ = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    }
    if (keymap_ == nullptr && context_ != nullptr) {
      // A fixed US keymap rather than the session's: only V, Insert, Ctrl and Shift are
      // pressed, and a small keymap without locale options survives the compositor's
      // recompilation (as the reference explains).
      const xkb_rule_names names = {
          .rules = "evdev", .model = "pc105", .layout = "us", .variant = nullptr, .options = ""
      };
      keymap_ = xkb_keymap_new_from_names(context_, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    }
    if (keyboard_ == nullptr || keymap_ == nullptr) {
      kLog.warning("cannot set up the virtual keyboard");
      return false;
    }
    char* text = xkb_keymap_get_as_string(keymap_, XKB_KEYMAP_FORMAT_TEXT_V1);
    if (text == nullptr) {
      return false;
    }
    const std::size_t size = std::strlen(text) + 1;
    // An anonymous file, not one in /tmp.
    const int fd = memfd_create("shelly-keymap", MFD_CLOEXEC);
    const bool written = fd >= 0 && ::write(fd, text, size) == static_cast<ssize_t>(size);
    std::free(text);
    if (!written) {
      if (fd >= 0) {
        close(fd);
      }
      kLog.warning("cannot write the virtual keyboard's keymap");
      return false;
    }
    zwp_virtual_keyboard_v1_keymap(keyboard_, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd, static_cast<std::uint32_t>(size));
    close(fd);
    ctrl_mask_ = modifier_mask(keymap_, XKB_MOD_NAME_CTRL);
    shift_mask_ = modifier_mask(keymap_, XKB_MOD_NAME_SHIFT);
    keymap_uploaded_ = true;
    return true;
  }

  void VirtualKeyboard::send_key(std::uint32_t key, bool pressed) {
    zwp_virtual_keyboard_v1_key(
        keyboard_, event_time_ms(), key, pressed ? WL_KEYBOARD_KEY_STATE_PRESSED : WL_KEYBOARD_KEY_STATE_RELEASED
    );
  }

  void VirtualKeyboard::send_modifiers(bool ctrl, bool shift) {
    std::uint32_t depressed = 0;
    if (ctrl) {
      depressed |= ctrl_mask_;
    }
    if (shift) {
      depressed |= shift_mask_;
    }
    zwp_virtual_keyboard_v1_modifiers(keyboard_, depressed, 0, 0, 0);
  }

  bool VirtualKeyboard::type(PasteChord chord) {
    if (!available() || !ensure_keymap()) {
      return false;
    }
    const bool ctrl = chord != PasteChord::ShiftInsert;
    const bool shift = chord != PasteChord::CtrlV;
    const std::uint32_t key = chord == PasteChord::ShiftInsert ? KEY_INSERT : KEY_V;
    if (ctrl) {
      send_key(KEY_LEFTCTRL, true);
    }
    if (shift) {
      send_key(KEY_LEFTSHIFT, true);
    }
    send_modifiers(ctrl, shift);
    send_key(key, true);
    send_key(key, false);
    if (shift) {
      send_key(KEY_LEFTSHIFT, false);
    }
    if (ctrl) {
      send_key(KEY_LEFTCTRL, false);
    }
    send_modifiers(false, false);
    wl_display_flush(display_);
    return true;
  }

} // namespace shelly::services
