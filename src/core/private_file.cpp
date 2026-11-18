#include "core/private_file.hpp"

#include "core/log.hpp"

#include <fstream>
#include <glib.h>
#include <sys/stat.h>

namespace shelly::private_file {

  namespace {

    constexpr log::Domain kLog{"files"};

  } // namespace

  bool ensure_directory(const std::filesystem::path& directory) {
    if (g_mkdir_with_parents(directory.c_str(), 0700) != 0) {
      kLog.warning("cannot create {}", directory.string());
      return false;
    }
    ::chmod(directory.c_str(), S_IRWXU);
    return true;
  }

  bool write(const std::filesystem::path& file, std::string_view data) {
    if (file.has_parent_path() && !ensure_directory(file.parent_path())) {
      return false;
    }
    GError* error = nullptr;
    const bool ok =
        g_file_set_contents_full(
            file.c_str(), data.data(), static_cast<gssize>(data.size()), G_FILE_SET_CONTENTS_CONSISTENT, 0600, &error
        )
        != 0;
    if (!ok) {
      kLog.warning("cannot write {}: {}", file.string(), error != nullptr ? error->message : "unknown error");
    }
    if (error != nullptr) {
      g_error_free(error);
    }
    return ok;
  }

  std::optional<std::string> read(const std::filesystem::path& file, std::size_t max_bytes) {
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(file, error);
    if (error || size > max_bytes) {
      return std::nullopt;
    }
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
      return std::nullopt;
    }
    std::string data(static_cast<std::size_t>(size), '\0');
    stream.read(data.data(), static_cast<std::streamsize>(size));
    if (static_cast<std::uintmax_t>(stream.gcount()) != size) {
      return std::nullopt;
    }
    return data;
  }

} // namespace shelly::private_file
