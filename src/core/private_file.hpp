#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

// Files that hold the user's own data (launch counts, clipboard history): private to
// the user and replaced atomically (CFG-01, NFR-05, D20). Blocking: call them from a
// worker thread (NFR-01).
namespace shelly::private_file {

  // Creates `directory` and its missing parents with mode 0700, and sets 0700 on
  // `directory` itself. False when it cannot be made.
  bool ensure_directory(const std::filesystem::path& directory);

  // Replaces `file` with `data`: written to a temporary file with mode 0600, then renamed
  // over it. The parent directory is created with mode 0700 when missing.
  bool write(const std::filesystem::path& file, std::string_view data);

  // The whole file, or nothing when it is missing, unreadable or larger than `max_bytes`.
  [[nodiscard]] std::optional<std::string> read(const std::filesystem::path& file, std::size_t max_bytes);

} // namespace shelly::private_file
