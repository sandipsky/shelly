#include "core/config/search.hpp"

#include <algorithm>
#include <glib.h>
#include <string>
#include <utility>

namespace shelly::config {

  namespace {

    // How much a hit in each field is worth: [starts a word, inside a word].
    struct Weight {
      int word_start;
      int inside;
    };
    constexpr Weight kLabel{100, 70};
    constexpr Weight kKeyword{60, 40};
    constexpr Weight kPlace{50, 30}; // Group, page and sub-page names.
    constexpr Weight kDescription{20, 10};
    constexpr int kWholeLabel = 200; // The query is the label itself.

    // Case-insensitive comparison form (SET-21). GLib's case folding handles more than ASCII.
    std::string fold(std::string_view text) {
      gchar* folded = g_utf8_casefold(text.data(), static_cast<gssize>(text.size()));
      std::string out{folded};
      g_free(folded);
      return out;
    }

    bool is_word_char(char c) {
      const auto byte = static_cast<unsigned char>(c);
      // Bytes of multi-byte UTF-8 sequences count as word characters.
      return byte >= 0x80 || g_ascii_isalnum(c) != 0;
    }

    // The worth of the best occurrence of `part` in `field`, or 0.
    int score_in(std::string_view field, std::string_view part, Weight weight) {
      int best = 0;
      for (std::size_t at = field.find(part); at != std::string_view::npos; at = field.find(part, at + 1)) {
        const bool starts_word = at == 0 || !is_word_char(field[at - 1]);
        best = std::max(best, starts_word ? weight.word_start : weight.inside);
        if (best == weight.word_start) {
          break;
        }
      }
      return best;
    }

    struct Entry {
      const Setting* setting;
      std::string label;
      std::vector<std::string> keywords;
      std::vector<std::string> places;
      std::string description;
    };

    Entry index(const Setting& setting) {
      Entry entry{&setting, fold(setting.label), {}, {}, fold(setting.description)};
      for (const std::string& keyword : setting.keywords) {
        entry.keywords.push_back(fold(keyword));
      }
      entry.places.push_back(fold(setting.group));
      entry.places.push_back(fold(page_title(setting.page)));
      if (!setting.subpage.empty()) {
        entry.places.push_back(fold(setting.subpage));
        entry.places.emplace_back("widgets"); // Part of the location (SET-22): "Bar › Widgets › Clock".
      }
      return entry;
    }

    int score_part(const Entry& entry, std::string_view part) {
      int best = score_in(entry.label, part, kLabel);
      for (const std::string& keyword : entry.keywords) {
        best = std::max(best, score_in(keyword, part, kKeyword));
      }
      for (const std::string& place : entry.places) {
        best = std::max(best, score_in(place, part, kPlace));
      }
      return std::max(best, score_in(entry.description, part, kDescription));
    }

    std::vector<std::string> split(std::string_view text) {
      std::vector<std::string> parts;
      std::size_t start = 0;
      while (start < text.size()) {
        while (start < text.size() && g_ascii_isspace(text[start]) != 0) {
          ++start;
        }
        std::size_t end = start;
        while (end < text.size() && g_ascii_isspace(text[end]) == 0) {
          ++end;
        }
        if (end > start) {
          parts.emplace_back(text.substr(start, end - start));
        }
        start = end;
      }
      return parts;
    }

  } // namespace

  std::vector<const Setting*> search_settings(std::string_view query, const std::vector<const Setting*>& candidates) {
    const std::string folded_query = fold(query);
    const std::vector<std::string> parts = split(folded_query);
    if (parts.empty()) {
      return {};
    }

    std::vector<std::pair<int, const Setting*>> hits;
    for (const Setting* setting : candidates) {
      const Entry entry = index(*setting);
      int total = 0;
      bool all_found = true;
      for (const std::string& part : parts) {
        const int score = score_part(entry, part);
        if (score == 0) {
          all_found = false;
          break;
        }
        total += score;
      }
      if (!all_found) {
        continue;
      }
      if (entry.label == folded_query) {
        total += kWholeLabel;
      }
      hits.emplace_back(total, setting);
    }

    std::ranges::stable_sort(hits, [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<const Setting*> out;
    out.reserve(hits.size());
    for (const auto& hit : hits) {
      out.push_back(hit.second);
    }
    return out;
  }

  std::vector<const Setting*> searchable_settings() {
    std::vector<const Setting*> out;
    for (const Setting& setting : Schema::instance().settings()) {
      if (setting.is_built()) {
        out.push_back(&setting);
      }
    }
    return out;
  }

} // namespace shelly::config
