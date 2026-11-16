#pragma once

#include <filesystem>

// Where Shelly keeps its files (CFG-01) and finds its data (BLD-02).
namespace shelly::paths {

  // Name of the environment variable that overrides the data directory, so both
  // executables run from the build tree without installing (BLD-02).
  inline constexpr const char* kDataDirEnv = "SHELLY_DATA_DIR";

  // $XDG_CONFIG_HOME/shelly
  [[nodiscard]] std::filesystem::path config_dir();
  // $XDG_CONFIG_HOME/shelly/config.toml: the one config file.
  [[nodiscard]] std::filesystem::path config_file();
  // $XDG_STATE_HOME/shelly: history, usage counts, window size.
  [[nodiscard]] std::filesystem::path state_dir();
  // $XDG_CACHE_HOME/shelly: thumbnails, weather cache.
  [[nodiscard]] std::filesystem::path cache_dir();
  // $XDG_RUNTIME_DIR, or an empty path when it is not set.
  [[nodiscard]] std::filesystem::path runtime_dir();

  // $SHELLY_DATA_DIR when set, otherwise the install location chosen at build time.
  [[nodiscard]] std::filesystem::path data_dir();
  [[nodiscard]] std::filesystem::path css_dir();
  [[nodiscard]] std::filesystem::path icon_font_file();
  // Root of an icon theme tree (hicolor/...) holding Shelly's own application icon.
  [[nodiscard]] std::filesystem::path icons_dir();

} // namespace shelly::paths
