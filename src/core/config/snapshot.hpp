#pragma once

#include "core/config/schema.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

// Reading config.toml into a validated, typed snapshot (CFG-03, CFG-07).
namespace shelly::config {

  // Something wrong with the file. Never fatal: the shell keeps running (CFG-03).
  struct Problem {
    enum class Severity {
      Warning, // A value was clamped, replaced by its default, or ignored.
      Error,   // The file could not be read or parsed at all.
    };

    Severity severity = Severity::Warning;
    std::string key; // Dotted key the problem is about; empty for syntax errors.
    int line = 0;    // 1-based; 0 when unknown.
    int column = 0;
    std::string message;

    bool operator==(const Problem&) const = default;
  };

  // "path:line:column: warning: key: message", the form compilers and editors understand.
  [[nodiscard]] std::string format_problem(const Problem& problem, const std::filesystem::path& file);

  // One validated value per schema setting. Cheap to copy and compare.
  class Snapshot {
  public:
    // Every setting at its default.
    Snapshot();

    // Throws std::out_of_range for a key that is not in the schema: that is a bug in
    // the caller, not a config problem.
    [[nodiscard]] const Value& get(std::string_view key) const;

    // False only for optional settings that are absent.
    [[nodiscard]] bool is_set(std::string_view key) const;

    // Typed access. Throws std::bad_variant_access when the setting has another type.
    [[nodiscard]] bool get_bool(std::string_view key) const;
    [[nodiscard]] std::int64_t get_int(std::string_view key) const;
    [[nodiscard]] double get_number(std::string_view key) const; // Float settings; also accepts Int ones.
    [[nodiscard]] const std::string& get_string(std::string_view key) const;
    [[nodiscard]] const StringList& get_list(std::string_view key) const;

    // Stores a value as given. Callers validate first (check_value).
    void set(std::string_view key, Value value);

    // Whether a setting's row should be shown or enabled (SET-11).
    [[nodiscard]] bool holds(const Condition& condition) const;

    // Keys whose values differ between the two snapshots, in schema order.
    [[nodiscard]] std::vector<std::string> changed_keys(const Snapshot& other) const;

    bool operator==(const Snapshot&) const = default;

  private:
    std::vector<Value> values_; // Parallel to Schema::settings().
  };

  // Enforces the rules that span several keys and reports what it had to change:
  //   - every widget sits in exactly one lane (WGT-01);
  //   - the session actions are a permutation of the five, and hidden ones exist (SES-01).
  // `position_of` gives the line and column to report for a key; it may return {0, 0}.
  struct Position {
    int line = 0;
    int column = 0;
  };
  void normalize(
      Snapshot& snapshot, std::vector<Problem>* problems = nullptr,
      Position (*position_of)(std::string_view key, const void* context) = nullptr, const void* context = nullptr
  );

  struct LoadResult {
    Snapshot snapshot;             // Defaults when the file is missing or could not be parsed.
    std::vector<Problem> problems; // In file order.
    bool parsed = true;            // False on a syntax or read error: keep the last good config (CFG-03).
    bool file_missing = false;     // A missing file is not a problem; it means defaults.
  };

  // Parses and validates TOML text. Pure.
  [[nodiscard]] LoadResult load_text(std::string_view text);

  // Reads and validates a config file.
  [[nodiscard]] LoadResult load_file(const std::filesystem::path& file);

} // namespace shelly::config
