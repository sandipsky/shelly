#pragma once

#include <limits>
#include <string_view>

// Fuzzy matching for the launcher (LCH-04): fzy's scorer, as the reference vendors it
// (third_party/fzy) and wraps it (src/launcher/fuzzy_match.cpp). Ported; see
// THIRD_PARTY_NOTICES.md.
namespace shelly::fuzzy {

  // The score of "no match".
  inline constexpr double kNoMatch = -std::numeric_limits<double>::infinity();
  // What an exact match (pattern and text equal, ignoring ASCII case) scores.
  inline constexpr double kExactMatch = 1024.0;

  [[nodiscard]] inline bool is_match(double score) noexcept { return score > kNoMatch; }

  // How well `pattern` matches `text`, case-insensitively (ASCII). Higher is better:
  //   - an empty pattern scores 0;
  //   - a pattern whose characters do not all occur in `text`, in order, is kNoMatch;
  //   - pattern and text of the same length (so equal) score kExactMatch;
  //   - otherwise fzy's score: consecutive characters and characters at the start of a
  //     word ("/", "-", "_", " ", ".", a capital after a lower-case letter) count more;
  //     gaps cost a little. Texts longer than 1024 bytes score kNoMatch.
  [[nodiscard]] double score(std::string_view pattern, std::string_view text);

} // namespace shelly::fuzzy
