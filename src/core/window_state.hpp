#pragma once

#include <filesystem>
#include <optional>

// A window's remembered size (SET-06), kept in the state directory (CFG-01).
namespace shelly {

  struct WindowState {
    int width = 0;
    int height = 0;
    bool maximized = false;

    bool operator==(const WindowState&) const = default;
  };

  // Nothing when the file is missing, unreadable, or holds no usable size.
  [[nodiscard]] std::optional<WindowState> load_window_state(const std::filesystem::path& file);

  // Writes the file atomically, private to the user, creating its directory if needed.
  // Returns false when that fails; the reason is logged.
  bool save_window_state(const std::filesystem::path& file, const WindowState& state);

} // namespace shelly
