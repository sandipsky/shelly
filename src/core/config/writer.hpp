#pragma once

#include "core/config/schema.hpp"

#include <filesystem>
#include <optional>
#include <span>
#include <string>

// Writing config.toml (CFG-04): take an advisory lock, re-read the file, apply the
// change, write a temporary file, rename it over the original.
//
// Both processes write (Settings; the shell for values changed from popups), so each
// write starts from what is on disk, not from what the writer last saw.
namespace shelly::config {

  struct Change {
    std::string key;
    std::optional<Value> value; // Nothing removes the key, which resets it to its default (SET-12).
  };

  struct WriteResult {
    bool ok = false;
    std::string error; // Why nothing was written.
  };

  // Applies the changes to the file as one atomic replacement. Normally that is a single
  // key; several are for edits that only make sense together, such as moving a widget
  // from one lane to another.
  //
  // Values are validated against the schema first; an invalid one fails the whole write.
  // A file that does not parse is left alone and reported: silently replacing a
  // hand-edited file would lose the user's work.
  //
  // Keys the schema does not know are kept. Comments and formatting are not (CFG-05).
  // Blocking: call it off the main loop (NFR-01). Store does.
  [[nodiscard]] WriteResult write_changes(const std::filesystem::path& file, std::span<const Change> changes);

} // namespace shelly::config
