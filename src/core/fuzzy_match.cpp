// Ported from fzy (https://github.com/jhawthorn/fzy), as vendored by Noctalia v5.5.0 in
// third_party/fzy, and from Noctalia's src/launcher/fuzzy_match.cpp.
//
// fzy: Copyright (c) 2014 John Hawthorn. MIT License.
// Noctalia: Copyright (c) 2026 noctalia-dev. MIT License.
// The full notices are in THIRD_PARTY_NOTICES.md.

#include "core/fuzzy_match.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace shelly::fuzzy {

  namespace {

    // fzy's config.h.
    constexpr double kGapLeading = -0.005;
    constexpr double kGapTrailing = -0.005;
    constexpr double kGapInner = -0.01;
    constexpr double kMatchConsecutive = 1.0;
    constexpr double kMatchSlash = 0.9;
    constexpr double kMatchWord = 0.8;
    constexpr double kMatchCapital = 0.7;
    constexpr double kMatchDot = 0.6;

    constexpr double kScoreMax = std::numeric_limits<double>::infinity();
    constexpr double kScoreMin = -std::numeric_limits<double>::infinity();
    constexpr std::size_t kMaxLength = 1024;

    bool is_lower(unsigned char c) { return c >= 'a' && c <= 'z'; }
    bool is_upper(unsigned char c) { return c >= 'A' && c <= 'Z'; }
    bool is_digit(unsigned char c) { return c >= '0' && c <= '9'; }
    unsigned char to_lower(unsigned char c) { return is_upper(c) ? static_cast<unsigned char>(c - 'A' + 'a') : c; }
    unsigned char to_upper(unsigned char c) { return is_lower(c) ? static_cast<unsigned char>(c - 'a' + 'A') : c; }

    // fzy's bonus.h: the bonus for matching `ch` right after `last`.
    double bonus(unsigned char last, unsigned char ch) {
      if (!is_lower(ch) && !is_digit(ch) && !is_upper(ch)) {
        return 0.0;
      }
      switch (last) {
      case '/':
        return kMatchSlash;
      case '-':
      case '_':
      case ' ':
        return kMatchWord;
      case '.':
        return kMatchDot;
      default:
        break;
      }
      return is_upper(ch) && is_lower(last) ? kMatchCapital : 0.0;
    }

    // fzy's has_match(): every needle character occurs in the haystack, in order. A
    // needle character matches itself and its upper-case form.
    bool has_match(std::string_view needle, std::string_view haystack) {
      std::size_t at = 0;
      for (const char raw : needle) {
        const auto c = static_cast<unsigned char>(raw);
        const unsigned char upper = to_upper(c);
        bool found = false;
        for (; at < haystack.size(); ++at) {
          const auto h = static_cast<unsigned char>(haystack[at]);
          if (h == c || h == upper) {
            found = true;
            ++at;
            break;
          }
        }
        if (!found) {
          return false;
        }
      }
      return true;
    }

    // fzy's match(). Only called with a haystack that has_match() accepted.
    double match(std::string_view needle, std::string_view haystack) {
      if (needle.empty()) {
        return kScoreMin;
      }
      const std::size_t n = needle.size();
      const std::size_t m = haystack.size();
      if (m > kMaxLength || n > m) {
        return kScoreMin;
      }
      if (n == m) {
        return kScoreMax; // Equal, ignoring case.
      }

      std::array<unsigned char, kMaxLength> lower_needle{};
      std::array<unsigned char, kMaxLength> lower_haystack{};
      std::array<double, kMaxLength> match_bonus{};
      for (std::size_t i = 0; i < n; ++i) {
        lower_needle[i] = to_lower(static_cast<unsigned char>(needle[i]));
      }
      unsigned char last = '/';
      for (std::size_t j = 0; j < m; ++j) {
        const auto ch = static_cast<unsigned char>(haystack[j]);
        lower_haystack[j] = to_lower(ch);
        match_bonus[j] = bonus(last, ch);
        last = ch;
      }

      // D: the best score at this position ending with a match. M: the best score at
      // this position. One row each, updated in place as fzy does.
      std::array<double, kMaxLength> D{};
      std::array<double, kMaxLength> M{};
      for (std::size_t i = 0; i < n; ++i) {
        double prev_score = kScoreMin;
        const double gap_score = i == n - 1 ? kGapTrailing : kGapInner;
        double prev_m = kScoreMin;
        double prev_d = kScoreMin;
        for (std::size_t j = 0; j < m; ++j) {
          if (lower_needle[i] == lower_haystack[j]) {
            double score = kScoreMin;
            if (i == 0) {
              score = (static_cast<double>(j) * kGapLeading) + match_bonus[j];
            } else if (j > 0) {
              // A consecutive match does not stack with the bonus.
              score = std::max(prev_m + match_bonus[j], prev_d + kMatchConsecutive);
            }
            prev_d = D[j];
            prev_m = M[j];
            D[j] = score;
            M[j] = prev_score = std::max(score, prev_score + gap_score);
          } else {
            prev_d = D[j];
            prev_m = M[j];
            D[j] = kScoreMin;
            M[j] = prev_score = prev_score + gap_score;
          }
        }
      }
      return M[m - 1];
    }

  } // namespace

  double score(std::string_view pattern, std::string_view text) {
    if (pattern.empty()) {
      return 0.0;
    }
    if (text.empty()) {
      return kNoMatch;
    }
    // As the reference: fzy's has_match() widens only lower-case needle characters to
    // either case, so the needle is lowered first; the scorer lowers the haystack itself.
    std::string needle(pattern);
    for (char& c : needle) {
      c = static_cast<char>(to_lower(static_cast<unsigned char>(c)));
    }
    if (!has_match(needle, text)) {
      return kNoMatch;
    }
    const double raw = match(needle, text);
    if (raw == kScoreMax) {
      return kExactMatch;
    }
    if (raw == kScoreMin || !std::isfinite(raw)) {
      return kNoMatch;
    }
    return raw;
  }

} // namespace shelly::fuzzy
