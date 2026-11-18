#pragma once

#include <functional>
#include <gtkmm/widget.h>
#include <optional>
#include <string>

namespace shelly::ui::bar {
  struct Services;
}

namespace shelly::ui {

  // The panels both a bar widget and `shelly msg` open (IPC-01): their ids, and their
  // bodies. Opened from a widget a panel appears on that bar's output (MON-03); through
  // IPC, centred on the output with keyboard focus (IPC-02).
  inline constexpr const char* kLauncherPanel = "launcher";
  inline constexpr const char* kClipboardPanel = "clipboard";
  inline constexpr const char* kSessionPanel = "session";
  inline constexpr const char* kWallpaperPanel = "wallpaper";

  // ARCH-25: the launcher has its own layer namespace; every other panel is shelly-panel.
  inline constexpr const char* kLauncherNamespace = "shelly-launcher";

  [[nodiscard]] std::function<Gtk::Widget*()> launcher_panel(const bar::Services& services);
  [[nodiscard]] std::function<Gtk::Widget*()> clipboard_panel(const bar::Services& services);
  [[nodiscard]] std::function<Gtk::Widget*()> session_panel(const bar::Services& services);
  [[nodiscard]] std::function<Gtk::Widget*()> wallpaper_panel(const bar::Services& services);

  // `shelly msg <launcher|clipboard|session|wallpaper> toggle`: closes the panel when it is open,
  // wherever it was opened from, else opens it centred on the focused output. Returns why
  // it cannot open (the clipboard without data-control, or with history off), or nothing.
  [[nodiscard]] std::optional<std::string> toggle_from_ipc(const std::string& id, const bar::Services& services);

} // namespace shelly::ui
