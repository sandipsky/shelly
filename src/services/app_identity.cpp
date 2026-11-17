#include "services/app_identity.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <optional>

namespace shelly::services {

  namespace {

    std::string lower(std::string_view text) {
      std::string out{text};
      for (char& c : out) {
        if (c >= 'A' && c <= 'Z') {
          c = static_cast<char>(c - 'A' + 'a');
        }
      }
      return out;
    }

    // Lower case, without the punctuation applications disagree about.
    std::string squashed(std::string_view text) {
      std::string out;
      for (const char c : lower(text)) {
        if (c != '.' && c != '-' && c != '_' && c != ' ' && c != '\t' && c != '\n' && c != '\r') {
          out.push_back(c);
        }
      }
      return out;
    }

    // "org.gnome.Nautilus" -> "Nautilus"; "a/b/foo" -> "foo".
    std::string_view tail_of(std::string_view id) {
      if (const std::size_t slash = id.rfind('/'); slash != std::string_view::npos) {
        id.remove_prefix(slash + 1);
      }
      if (const std::size_t dot = id.rfind('.'); dot != std::string_view::npos) {
        id.remove_prefix(dot + 1);
      }
      return id;
    }

    // How well an entry answers to an app id: 1 is strongest, 0 is not at all.
    int match_strength(const AppEntry& entry, const std::string& app_lower, const std::string& app_squashed) {
      if (!entry.id.empty() && lower(entry.id) == app_lower) {
        return 1;
      }
      if (!entry.startup_wm_class.empty() && lower(entry.startup_wm_class) == app_lower) {
        return 2;
      }
      if (!entry.id.empty() && !app_squashed.empty() && squashed(entry.id) == app_squashed) {
        return 3;
      }
      if (!entry.startup_wm_class.empty()
          && !app_squashed.empty()
          && squashed(entry.startup_wm_class) == app_squashed) {
        return 4;
      }
      if (!entry.name.empty() && lower(entry.name) == app_lower) {
        return 5;
      }
      return 0;
    }

    // Step 2a: the single entry with the strongest match; a tie is no match.
    const AppEntry* ranked_match(const std::vector<AppEntry>& entries, const std::string& app_lower) {
      const std::string app_squashed = squashed(app_lower);
      const AppEntry* best = nullptr;
      int best_strength = 0;
      bool tie = false;
      for (const AppEntry& entry : entries) {
        const int strength = match_strength(entry, app_lower, app_squashed);
        if (strength == 0) {
          continue;
        }
        if (best == nullptr || strength < best_strength) {
          best = &entry;
          best_strength = strength;
          tie = false;
        } else if (strength == best_strength && entry.id != best->id) {
          tie = true;
        }
      }
      return tie ? nullptr : best;
    }

    // Step 2b: entries whose desktop id ends in the same word as the app id.
    const AppEntry* tail_match(const std::vector<AppEntry>& entries, const std::string& app_lower) {
      const std::string tail{tail_of(app_lower)};
      if (tail.empty() || tail == app_lower) {
        return nullptr;
      }
      std::vector<const AppEntry*> candidates;
      for (const AppEntry& entry : entries) {
        if (lower(tail_of(entry.id)) == tail) {
          candidates.push_back(&entry);
        }
      }
      if (candidates.size() == 1) {
        return candidates.front();
      }
      // Several: only one that also answers to the tail by the stricter rules will do.
      const std::string tail_squashed = squashed(tail);
      const AppEntry* chosen = nullptr;
      for (const AppEntry* candidate : candidates) {
        if (match_strength(*candidate, tail, tail_squashed) == 0) {
          continue;
        }
        if (chosen != nullptr) {
          return nullptr;
        }
        chosen = candidate;
      }
      return chosen;
    }

    constexpr std::array<std::string_view, 9> kStopWords = {
        "app", "application", "client", "desktop", "flatpak", "gui", "launcher", "linux", "wrapped",
    };

    // Runs of letters and digits, lower case, without the short and the meaningless ones.
    std::vector<std::string> tokens_of(std::string_view text) {
      std::vector<std::string> tokens;
      std::string current;
      const auto flush = [&] {
        if (current.size() >= 4 && std::ranges::find(kStopWords, std::string_view{current}) == kStopWords.end()) {
          tokens.push_back(current);
        }
        current.clear();
      };
      for (const char c : lower(text)) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
          current.push_back(c);
        } else {
          flush();
        }
      }
      flush();
      return tokens;
    }

    // Step 2c: the entry that shares the most with the app id, word for word.
    const AppEntry* token_match(const std::vector<AppEntry>& entries, const std::string& app_lower) {
      const std::vector<std::string> wanted = tokens_of(tail_of(app_lower));
      if (wanted.empty()) {
        return nullptr;
      }
      const AppEntry* best = nullptr;
      std::size_t best_score = 0;
      bool tie = false;
      for (const AppEntry& entry : entries) {
        std::vector<std::string> have = tokens_of(entry.id);
        for (std::string& token : tokens_of(entry.startup_wm_class)) {
          have.push_back(std::move(token));
        }
        std::size_t score = 0;
        for (const std::string& token : wanted) {
          if (std::ranges::find(have, token) != have.end()) {
            score += token.size();
          }
        }
        if (score == 0) {
          continue;
        }
        if (score > best_score) {
          best = &entry;
          best_score = score;
          tie = false;
        } else if (score == best_score) {
          tie = true;
        }
      }
      return tie ? nullptr : best;
    }

    constexpr std::string_view kSteamPrefix = "steam_app_";

    // Step 2d: Steam games call themselves steam_app_<number>.
    const AppEntry* steam_match(const std::vector<AppEntry>& entries, const std::string& app_lower) {
      const std::string needle = "rungameid/" + app_lower.substr(kSteamPrefix.size());
      for (const AppEntry& entry : entries) {
        if (lower(entry.startup_wm_class) == app_lower || entry.exec.find(needle) != std::string::npos) {
          return &entry;
        }
      }
      return nullptr;
    }

    // Steps 3 to 5: looser keys, each pointing at an icon name. The first entry to claim
    // a key keeps it.
    std::map<std::string, std::string, std::less<>> icon_index(const std::vector<AppEntry>& entries) {
      std::map<std::string, std::string, std::less<>> index;
      const auto claim = [&index](std::string_view key, const std::string& icon) {
        if (key.empty()) {
          return;
        }
        index.emplace(std::string{key}, icon);
        index.emplace(lower(key), icon);
      };
      for (const AppEntry& entry : entries) {
        if (entry.id.empty() || entry.icon.empty()) {
          continue;
        }
        claim(entry.id, entry.icon);
        if (const std::size_t dot = entry.id.rfind('.'); dot != std::string::npos) {
          claim(std::string_view{entry.id}.substr(dot + 1), entry.icon);
        }
        for (const std::string_view suffix : {std::string_view{"-bin"}, std::string_view{"-desktop"}}) {
          if (entry.id.size() > suffix.size() && entry.id.ends_with(suffix)) {
            claim(std::string_view{entry.id}.substr(0, entry.id.size() - suffix.size()), entry.icon);
          }
        }
        claim(entry.startup_wm_class, entry.icon);
      }
      return index;
    }

  } // namespace

  const AppEntry* find_entry(const std::vector<AppEntry>& entries, std::string_view app_id) {
    if (app_id.empty()) {
      return nullptr;
    }
    const std::string app_lower = lower(app_id);
    const bool steam = app_lower.starts_with(kSteamPrefix);

    if (const AppEntry* entry = ranked_match(entries, app_lower)) {
      return entry;
    }
    if (const AppEntry* entry = tail_match(entries, app_lower)) {
      return entry;
    }
    if (!steam) {
      if (const AppEntry* entry = token_match(entries, app_lower)) {
        return entry;
      }
    } else if (app_lower.size() > kSteamPrefix.size()) {
      if (const AppEntry* entry = steam_match(entries, app_lower)) {
        return entry;
      }
    }
    return nullptr;
  }

  std::vector<std::string> icon_candidates(const std::vector<AppEntry>& entries, std::string_view app_id) {
    std::vector<std::string> names;
    if (app_id.empty()) {
      return names;
    }
    const auto add = [&names](const std::string& name) {
      if (!name.empty() && std::ranges::find(names, name) == names.end()) {
        names.push_back(name);
      }
    };

    if (const AppEntry* entry = find_entry(entries, app_id)) {
      add(entry->icon);
    }

    const auto index = icon_index(entries);
    const auto look_up = [&](std::string_view key) {
      if (const auto found = index.find(key); found != index.end()) {
        add(found->second);
      }
    };
    look_up(app_id);
    look_up(lower(app_id));
    if (const std::size_t slash = app_id.rfind('/'); slash != std::string_view::npos) {
      look_up(app_id.substr(slash + 1));
    }

    // Last: many applications use their app id as their icon's name.
    add(std::string{app_id});
    return names;
  }

  std::string application_name(const std::vector<AppEntry>& entries, std::string_view app_id) {
    if (const AppEntry* entry = find_entry(entries, app_id); entry != nullptr && !entry->name.empty()) {
      return entry->name;
    }
    return std::string{app_id};
  }

} // namespace shelly::services
