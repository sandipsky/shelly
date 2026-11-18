#pragma once

#include "core/config/schema.hpp"

#include <filesystem>
#include <map>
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

  // One table of a family of named tables (Family), such as [notification.filter.mail]:
  // a value for every field of the family, the default where the file has none.
  struct Member {
    std::string name;
    std::map<std::string, Value, std::less<>> values; // By field name ("match").

    // Throw std::out_of_range for a field the family does not have.
    [[nodiscard]] const Value& get(std::string_view field) const;
    [[nodiscard]] bool is_set(std::string_view field) const;
    [[nodiscard]] bool get_bool(std::string_view field) const;
    [[nodiscard]] std::int64_t get_int(std::string_view field) const;
    [[nodiscard]] const std::string& get_string(std::string_view field) const;
    [[nodiscard]] const StringList& get_list(std::string_view field) const;

    bool operator==(const Member&) const = default;
  };

  // A member of `family` named `name` with every field at its default.
  [[nodiscard]] Member default_member(const Family& family, std::string name);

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

    // The members of a family ("notification.filter"), in name order; empty when the file
    // holds none. Throws std::out_of_range for a key that is not a family.
    [[nodiscard]] const std::vector<Member>& members(std::string_view family) const;
    // Sets one field of a member, adding the member (with defaults) when it is new.
    // Callers validate first.
    void set_member_field(const MemberKey& key, Value value);
    // Removes a whole member; nothing when there is none.
    void remove_member(std::string_view family, std::string_view name);
    // Adds a member as given, replacing one of the same name.
    void put_member(std::string_view family, Member member);

    // Whether a setting's row should be shown or enabled (SET-11).
    [[nodiscard]] bool holds(const Condition& condition) const;

    // Keys whose values differ between the two snapshots, in schema order. A family whose
    // members differ is reported by its own key ("notification.filter").
    [[nodiscard]] std::vector<std::string> changed_keys(const Snapshot& other) const;

    bool operator==(const Snapshot&) const = default;

  private:
    std::vector<Value> values_;                                       // Parallel to Schema::settings().
    std::map<std::string, std::vector<Member>, std::less<>> members_; // By family key.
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
