// Ported from Noctalia v5.5.0: src/launcher/app_provider.cpp, src/shell/launcher/launcher_panel.cpp
// (usage boost), src/system/desktop_entry_launch.cpp, src/system/terminal_launch.cpp.
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.

#include "core/launcher.hpp"

#include "core/fuzzy_match.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <nlohmann/json.hpp>

namespace shelly::launcher {

  namespace {

    // app_provider.cpp: a name match always ranks above anything else.
    constexpr double kNameMatchPriority = 3000.0;
    constexpr double kLocalizedNameMatchPriority = 1500.0;
    constexpr double kNamePrefixBonus = 500.0;
    constexpr double kNameWeight = 5.0;
    constexpr double kGenericNameWeight = 2.0;
    constexpr double kKeywordWeight = 0.8;
    constexpr double kCategoryWeight = 0.3;
    constexpr double kIdWeight = 1.5;
    constexpr double kExecWeight = 1.0;

    // launcher_panel.cpp: usage nudges close matches only.
    constexpr double kUsageScorePerCount = 0.1;
    constexpr double kTypedUsageScoreCap = 0.5;

    // The best score of `pattern` over a ';'-separated list, times `weight`.
    double score_list(std::string_view pattern, std::string_view list, double weight) {
      double best = fuzzy::kNoMatch;
      std::size_t start = 0;
      while (start < list.size()) {
        const std::size_t semi = list.find(';', start);
        const std::string_view word =
            semi == std::string_view::npos ? list.substr(start) : list.substr(start, semi - start);
        if (!word.empty()) {
          best = std::max(best, fuzzy::score(pattern, word) * weight);
        }
        if (semi == std::string_view::npos) {
          break;
        }
        start = semi + 1;
      }
      return best;
    }

    // desktop_entry_launch.cpp: \s \n \t \r \\ decoded; any other \X becomes X.
    std::string decode_value(std::string_view value) {
      std::string result;
      result.reserve(value.size());
      for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '\\' && i + 1 < value.size()) {
          const char next = value[i + 1];
          switch (next) {
          case 's':
            result += ' ';
            break;
          case 'n':
            result += '\n';
            break;
          case 't':
            result += '\t';
            break;
          case 'r':
            result += '\r';
            break;
          default:
            result += next;
            break;
          }
          ++i;
          continue;
        }
        result += value[i];
      }
      return result;
    }

    // Field codes are removed with one following space, never expanded; %% is %.
    std::string strip_field_codes(std::string_view exec) {
      constexpr std::string_view kCodes = "fFuUdDnNick";
      std::string result;
      result.reserve(exec.size());
      for (std::size_t i = 0; i < exec.size(); ++i) {
        if (exec[i] == '%' && i + 1 < exec.size()) {
          const char next = exec[i + 1];
          if (kCodes.find(next) != std::string_view::npos) {
            ++i;
            if (i + 1 < exec.size() && exec[i + 1] == ' ') {
              ++i;
            }
            continue;
          }
          if (next == '%') {
            result += '%';
            ++i;
            continue;
          }
        }
        result += exec[i];
      }
      while (!result.empty() && result.back() == ' ') {
        result.pop_back();
      }
      // Flatpak's file-forwarding markers left empty by the stripping.
      for (std::size_t pos = 0;;) {
        pos = result.find("@@u", pos);
        if (pos == std::string::npos) {
          break;
        }
        const std::size_t end = result.find("@@", pos + 3);
        if (end == std::string::npos) {
          break;
        }
        const bool blank = std::all_of(
            result.begin() + static_cast<std::ptrdiff_t>(pos + 3), result.begin() + static_cast<std::ptrdiff_t>(end),
            [](char c) { return c == ' '; }
        );
        if (blank) {
          result.erase(pos, end + 2 - pos);
        } else {
          pos = end + 2;
        }
      }
      return result;
    }

    bool is_env_assignment(std::string_view word) {
      const std::size_t equals = word.find('=');
      if (equals == std::string_view::npos
          || equals == 0
          || std::isdigit(static_cast<unsigned char>(word.front())) != 0) {
        return false;
      }
      return std::ranges::all_of(word.substr(0, equals), [](unsigned char c) {
        return std::isalnum(c) != 0 || c == '_';
      });
    }

    std::string expand_home(const std::string& program, const std::string& home) {
      if (program.empty() || program.front() != '~' || home.empty()) {
        return program;
      }
      return home + program.substr(1);
    }

    // terminal_launch.cpp: $TERMINAL, then the first of a fixed list on PATH.
    std::vector<std::string> discover_terminal(const PrepareOptions& options) {
      const auto exists = [&options](const std::string& program) { return options.exists && options.exists(program); };
      if (!options.terminal_candidates.empty()) {
        for (const std::string& candidate : options.terminal_candidates) {
          std::vector<std::string> terminal = tokenize(candidate);
          if (!terminal.empty() && exists(terminal.front())) {
            return terminal;
          }
        }
        return {};
      }
      if (!options.terminal_variable.empty()) {
        std::vector<std::string> terminal = tokenize(options.terminal_variable);
        if (!terminal.empty() && exists(terminal.front())) {
          return terminal;
        }
      }
      constexpr std::array<std::string_view, 11> kTerminals = {
          "x-terminal-emulator", "ghostty", "kitty",  "alacritty", "wezterm", "foot", "konsole",
          "gnome-terminal",      "kgx",     "ptyxis", "xterm",
      };
      for (const std::string_view candidate : kTerminals) {
        if (exists(std::string{candidate})) {
          return {std::string{candidate}};
        }
      }
      return {};
    }

  } // namespace

  std::string ascii_lower(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
      if (c >= 'A' && c <= 'Z') {
        c = static_cast<char>(c - 'A' + 'a');
      }
    }
    return out;
  }

  double score(std::string_view pattern, const Searchable& app) {
    if (pattern.empty()) {
      return 0.0;
    }
    double name = fuzzy::score(pattern, app.name) * kNameWeight;
    if (fuzzy::is_match(name) && app.name.starts_with(pattern)) {
      name += kNamePrefixBonus;
    }
    // The application's name is the primary field.
    if (fuzzy::is_match(name)) {
      return name + kNameMatchPriority;
    }
    double alias = fuzzy::kNoMatch;
    for (const std::string& other : app.aliases) {
      alias = std::max(alias, fuzzy::score(pattern, other) * kNameWeight);
    }
    if (fuzzy::is_match(alias)) {
      return alias + kLocalizedNameMatchPriority;
    }
    return std::max({
        fuzzy::score(pattern, app.generic_name) * kGenericNameWeight,
        score_list(pattern, app.keywords, kKeywordWeight),
        score_list(pattern, app.categories, kCategoryWeight),
        fuzzy::score(pattern, app.id) * kIdWeight,
        fuzzy::score(pattern, app.exec) * kExecWeight,
    });
  }

  double usage_boost(int launches, bool typed_query) {
    if (launches <= 0) {
      return 0.0;
    }
    const double boost = static_cast<double>(launches) * kUsageScorePerCount;
    return typed_query ? std::min(boost, kTypedUsageScoreCap) : boost;
  }

  std::vector<Ranked> rank(
      std::string_view query, std::size_t count, const std::function<const Searchable&(std::size_t)>& app,
      const std::function<int(std::size_t)>& launches
  ) {
    const std::string pattern = ascii_lower(query); // Not trimmed, as the reference.
    const bool typed = !pattern.empty();
    std::vector<Ranked> ranked;
    for (std::size_t index = 0; index < count; ++index) {
      const double value = typed ? score(pattern, app(index)) : 0.0;
      if (fuzzy::is_match(value)) {
        ranked.push_back(Ranked{index, value});
      }
    }
    const auto by_score = [](const Ranked& a, const Ranked& b) { return a.score > b.score; };
    if (typed) {
      // The best kMaxResults by raw score, before usage counts: usage cannot lift the
      // next one in (as the reference). Stable, so ties stay alphabetical.
      std::ranges::stable_sort(ranked, by_score);
      if (ranked.size() > kMaxResults) {
        ranked.resize(kMaxResults);
      }
    }
    if (launches) {
      for (Ranked& entry : ranked) {
        entry.score += usage_boost(launches(entry.index), typed);
      }
    }
    std::ranges::stable_sort(ranked, by_score);
    return ranked;
  }

  std::vector<std::string> tokenize(std::string_view command) {
    std::vector<std::string> args;
    std::string current;
    bool in_single = false;
    bool in_double = false;
    for (std::size_t i = 0; i < command.size(); ++i) {
      const char c = command[i];
      if (c == '\\' && in_double && i + 1 < command.size()) {
        const char next = command[i + 1];
        if (next == '"' || next == '`' || next == '$' || next == '\\') {
          current += next;
          ++i;
          continue;
        }
      }
      if (c == '\'' && !in_double) {
        in_single = !in_single;
        continue;
      }
      if (c == '"' && !in_single) {
        in_double = !in_double;
        continue;
      }
      if (c == ' ' && !in_single && !in_double) {
        if (!current.empty()) {
          args.push_back(std::move(current));
          current.clear();
        }
        continue;
      }
      current += c;
    }
    if (!current.empty()) {
      args.push_back(std::move(current));
    }
    return args;
  }

  std::optional<std::vector<std::string>>
  prepare_command(std::string_view raw_exec, bool terminal, const PrepareOptions& options) {
    const std::string exec = strip_field_codes(decode_value(raw_exec));
    std::vector<std::string> args;
    if (terminal) {
      if (exec.empty()) {
        return std::nullopt;
      }
      args = discover_terminal(options);
      if (args.empty()) {
        return std::nullopt;
      }
      if (args.front().find('/') != std::string::npos) {
        args.front() = expand_home(args.front(), options.home);
      }
      const std::string& program = args.front();
      const bool separator = program == "gnome-terminal" || program == "kgx" || program == "ptyxis";
      args.emplace_back(separator ? "--" : "-e");
      args.emplace_back("sh");
      args.emplace_back("-lc");
      args.push_back(exec);
    } else {
      args = tokenize(exec);
    }

    const auto program =
        std::ranges::find_if_not(args, [](const std::string& word) { return is_env_assignment(word); });
    if (program == args.end()) {
      return std::nullopt;
    }
    if (program->find('/') != std::string::npos) {
      *program = expand_home(*program, options.home);
    }
    if (program != args.begin()) {
      args.insert(args.begin(), "env");
    }
    return args;
  }

  std::string dbus_object_path(std::string_view application_id) {
    std::string path = "/";
    for (const char c : application_id) {
      path += c == '.' ? '/' : c == '-' ? '_' : c;
    }
    return path;
  }

  std::map<std::string, int> parse_usage(std::string_view json) {
    std::map<std::string, int> usage;
    const nlohmann::json parsed = nlohmann::json::parse(json, nullptr, false);
    if (!parsed.is_object()) {
      return usage;
    }
    for (const auto& [path, count] : parsed.items()) {
      if (count.is_number_integer() && count.get<int>() > 0) {
        usage[path] = count.get<int>();
      }
    }
    return usage;
  }

  std::string serialize_usage(const std::map<std::string, int>& usage) {
    nlohmann::json json = nlohmann::json::object();
    for (const auto& [path, count] : usage) {
      json[path] = count;
    }
    return json.dump(2) + "\n";
  }

} // namespace shelly::launcher
