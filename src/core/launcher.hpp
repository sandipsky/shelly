#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The launcher's logic that needs no display (LCH-03 to LCH-07; docs/parity/launcher.md):
// ranking applications against a query, and turning a desktop entry's Exec line into the
// arguments of a process.
//
// Ported from Noctalia v5.5.0: src/launcher/app_provider.cpp (scoring), the usage boost
// of src/shell/launcher/launcher_panel.cpp, src/system/desktop_entry_launch.cpp and
// src/system/terminal_launch.cpp. Copyright (c) 2026 noctalia-dev. MIT licence; see
// THIRD_PARTY_NOTICES.md.
namespace shelly::launcher {

  // ---- Ranking (LCH-04) ---------------------------------------------------------------------

  // What one application is matched on, every field lower-cased (ASCII only, as the
  // reference). Lists are ';'-separated, as in the desktop file.
  struct Searchable {
    std::string name;
    std::string generic_name;
    std::string keywords;
    std::string categories;
    std::string id;                   // The desktop id without ".desktop".
    std::string exec;                 // The whole raw Exec line.
    std::vector<std::string> aliases; // Names in other languages.

    bool operator==(const Searchable&) const = default;
  };

  // ASCII lower case, byte by byte (the reference's StringUtils::toLower).
  [[nodiscard]] std::string ascii_lower(std::string_view text);

  // How well `pattern` (already lower-cased) matches an application; fuzzy::kNoMatch when
  // it does not. Name matches score above 2900, names in other languages from 1500, and
  // anything else (generic name, keywords, categories, id, Exec) at most 2048.
  [[nodiscard]] double score(std::string_view pattern, const Searchable& app);

  // At most this many applications are listed for a typed query.
  inline constexpr std::size_t kMaxResults = 50;
  // A calculation's place in the list: above every application.
  inline constexpr double kCalculationScore = 10000.0;

  // The boost a launch count gives: 0.1 a launch, at most 0.5 for a typed query.
  [[nodiscard]] double usage_boost(int launches, bool typed_query);

  struct Ranked {
    std::size_t index = 0; // Into the list given to rank().
    double score = 0.0;
  };

  // The applications to show for `query`, best first (LCH-04):
  //   - empty query: all of them, by launch count, then in the list's own order;
  //   - otherwise the best kMaxResults matches by score, each lifted by its usage boost;
  //     equal scores keep the list's order (docs/parity/launcher.md, point 6).
  // The `count` applications are in alphabetical order; `app` gives each one, `launches`
  // each one's launch count.
  [[nodiscard]] std::vector<Ranked> rank(
      std::string_view query, std::size_t count, const std::function<const Searchable&(std::size_t)>& app,
      const std::function<int(std::size_t)>& launches
  );

  [[nodiscard]] inline std::vector<Ranked>
  rank(std::string_view query, const std::vector<Searchable>& apps, const std::function<int(std::size_t)>& launches) {
    return rank(query, apps.size(), [&apps](std::size_t index) -> const Searchable& { return apps[index]; }, launches);
  }

  // ---- Launching (LCH-07) -----------------------------------------------------------------------

  // Whether a program can be run: on PATH, or an executable path when it has a '/'.
  using ProgramLookup = std::function<bool(const std::string&)>;

  struct PrepareOptions {
    ProgramLookup exists;
    // $TERMINAL, or empty.
    std::string terminal_variable;
    // When not empty, the terminals to try instead of $TERMINAL and the built-in list.
    std::vector<std::string> terminal_candidates;
    // ~ at the start of a program path.
    std::string home;
  };

  // The arguments of the process for a raw Exec value, as the reference prepares them:
  // escapes decoded, field codes removed (nothing is expanded), split at spaces outside
  // quotes, leading VAR=value words turned into `env VAR=value ...`. A terminal
  // application runs as `<terminal> -e sh -lc "<Exec>"` (`--` for gnome-terminal, kgx and
  // ptyxis). Nothing when no program is left, or no terminal is found.
  [[nodiscard]] std::optional<std::vector<std::string>>
  prepare_command(std::string_view raw_exec, bool terminal, const PrepareOptions& options);

  // Splits a command line at spaces outside single and double quotes.
  [[nodiscard]] std::vector<std::string> tokenize(std::string_view command);

  // The D-Bus object path of an application that is DBusActivatable: "/" and its id with
  // '.' as '/' and '-' as '_' (the desktop-entry specification).
  [[nodiscard]] std::string dbus_object_path(std::string_view application_id);

  // ---- Usage (LCH-04) ---------------------------------------------------------------------------

  // Launch counts by desktop file path: $XDG_STATE_HOME/shelly/launcher-usage.json,
  // {"<path>": count}. A file that cannot be read gives an empty map.
  [[nodiscard]] std::map<std::string, int> parse_usage(std::string_view json);
  [[nodiscard]] std::string serialize_usage(const std::map<std::string, int>& usage);

} // namespace shelly::launcher
