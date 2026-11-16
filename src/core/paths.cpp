#include "core/paths.hpp"

#include "shelly_build_config.hpp"

#include <cstdlib>
#include <string>

namespace shelly::paths {

  namespace {

    namespace fs = std::filesystem;

    constexpr const char* kAppDir = "shelly";

    // The XDG base directory spec ignores relative paths in these variables.
    fs::path absolute_env(const char* name) {
      const char* value = std::getenv(name);
      if (value == nullptr || value[0] != '/') {
        return {};
      }
      return fs::path{value};
    }

    fs::path home() {
      const fs::path from_env = absolute_env("HOME");
      return from_env.empty() ? fs::path{"/"} : from_env;
    }

    fs::path xdg_dir(const char* variable, const char* home_relative_fallback) {
      const fs::path from_env = absolute_env(variable);
      return (from_env.empty() ? home() / home_relative_fallback : from_env) / kAppDir;
    }

  } // namespace

  fs::path config_dir() { return xdg_dir("XDG_CONFIG_HOME", ".config"); }

  fs::path config_file() { return config_dir() / "config.toml"; }

  fs::path state_dir() { return xdg_dir("XDG_STATE_HOME", ".local/state"); }

  fs::path cache_dir() { return xdg_dir("XDG_CACHE_HOME", ".cache"); }

  fs::path runtime_dir() { return absolute_env("XDG_RUNTIME_DIR"); }

  fs::path data_dir() {
    const char* override_dir = std::getenv(kDataDirEnv);
    if (override_dir != nullptr && override_dir[0] != '\0') {
      return fs::path{override_dir};
    }
    return fs::path{SHELLY_INSTALLED_DATA_DIR};
  }

  fs::path css_dir() { return data_dir() / "css"; }

  // DS-30 names this path. The build stages the owner's assets/tabler.ttf here.
  fs::path icon_font_file() { return data_dir() / "fonts" / "tabler-icons.ttf"; }

  fs::path icons_dir() {
    // Uninstalled, the icon tree is staged inside the data directory. Installed, the
    // application icon lives in the system icon theme and this directory does not exist.
    return data_dir() / "icons";
  }

} // namespace shelly::paths
