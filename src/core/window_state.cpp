#include "core/window_state.hpp"

#include "core/log.hpp"

#include <glib.h>
#include <system_error>

namespace shelly {

  namespace {

    constexpr log::Domain kLog{"state"};

    constexpr const char* kGroup = "window";

  } // namespace

  std::optional<WindowState> load_window_state(const std::filesystem::path& file) {
    GKeyFile* keys = g_key_file_new();
    GError* error = nullptr;
    std::optional<WindowState> out;
    if (g_key_file_load_from_file(keys, file.c_str(), G_KEY_FILE_NONE, &error) != 0) {
      WindowState state;
      state.width = g_key_file_get_integer(keys, kGroup, "width", nullptr);
      state.height = g_key_file_get_integer(keys, kGroup, "height", nullptr);
      state.maximized = g_key_file_get_boolean(keys, kGroup, "maximized", nullptr) != 0;
      if (state.width > 0 && state.height > 0) {
        out = state;
      }
    } else if (!g_error_matches(error, G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
      kLog.warning("cannot read {}: {}", file.string(), error->message);
    }
    if (error != nullptr) {
      g_error_free(error);
    }
    g_key_file_free(keys);
    return out;
  }

  bool save_window_state(const std::filesystem::path& file, const WindowState& state) {
    std::error_code fs_error;
    const std::filesystem::path directory = file.parent_path();
    if (std::filesystem::create_directories(directory, fs_error)) {
      std::filesystem::permissions(directory, std::filesystem::perms::owner_all, fs_error);
    }

    GKeyFile* keys = g_key_file_new();
    g_key_file_set_integer(keys, kGroup, "width", state.width);
    g_key_file_set_integer(keys, kGroup, "height", state.height);
    g_key_file_set_boolean(keys, kGroup, "maximized", state.maximized ? TRUE : FALSE);
    gsize length = 0;
    gchar* data = g_key_file_to_data(keys, &length, nullptr);
    g_key_file_free(keys);

    GError* error = nullptr;
    // Atomic replace, mode 0600 like every file Shelly creates for the user (D20).
    const bool ok = g_file_set_contents_full(
                        file.c_str(), data, static_cast<gssize>(length), G_FILE_SET_CONTENTS_CONSISTENT, 0600, &error
                    )
        != 0;
    g_free(data);
    if (!ok) {
      kLog.warning("cannot write {}: {}", file.string(), error != nullptr ? error->message : "unknown error");
    }
    if (error != nullptr) {
      g_error_free(error);
    }
    return ok;
  }

} // namespace shelly
