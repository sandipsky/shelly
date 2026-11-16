#pragma once

#include "glyph_table.hpp" // Generated at build time from the Tabler Icons font (DS-31).

#include <optional>
#include <string>
#include <string_view>

// Tabler glyph lookup (DS-30 to DS-32).
//
// Glyph names in source code go through glyph("name"), which is evaluated at compile
// time: a name the bundled font does not have, or a "-filled" variant, stops the build.
// Names that arrive at run time (config values such as widget.launcher.icon) go
// through find_glyph(), which reports failure instead.
namespace shelly::glyphs {

  // Pango family name of the icon font, read from the font file itself.
  inline constexpr std::string_view kFontFamily = detail::kFontFamily;

  inline constexpr std::size_t kCount = detail::kTable.size();

  [[nodiscard]] constexpr std::optional<char32_t> find_glyph(std::string_view name) {
    std::size_t low = 0;
    std::size_t high = detail::kTable.size();
    while (low < high) {
      const std::size_t middle = low + (high - low) / 2;
      const int order = detail::kTable[middle].name.compare(name);
      if (order == 0) {
        return detail::kTable[middle].codepoint;
      }
      if (order < 0) {
        low = middle + 1;
      } else {
        high = middle;
      }
    }
    return std::nullopt;
  }

  namespace detail {
    // Deliberately not constexpr: reaching it during constant evaluation is the error.
    inline void unknown_tabler_glyph_name() {}
  } // namespace detail

  // A glyph named in source code. Construct it only through glyph().
  struct Glyph {
    char32_t codepoint = 0;

    constexpr bool operator==(const Glyph&) const = default;
  };

  // Compile-time lookup. An unknown name is a build error (DS-31):
  //   error: call to non-'constexpr' function 'unknown_tabler_glyph_name'
  [[nodiscard]] consteval Glyph glyph(std::string_view name) {
    const std::optional<char32_t> codepoint = find_glyph(name);
    if (!codepoint) {
      detail::unknown_tabler_glyph_name();
    }
    return Glyph{*codepoint};
  }

  // The glyph as UTF-8 text, ready for a label that uses the icon font.
  [[nodiscard]] std::string to_utf8(char32_t codepoint);
  [[nodiscard]] inline std::string to_utf8(Glyph g) { return to_utf8(g.codepoint); }

} // namespace shelly::glyphs
