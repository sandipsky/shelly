#include "core/glyphs.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>

namespace glyphs = shelly::glyphs;

// Codepoints are written as numbers here: a Private Use Area character typed into the
// source is invisible in most editors.
constexpr char32_t kLatinSmallEAcute = 0xE9;
constexpr char32_t kTablerAB = 0xEC36;   // "a-b", in the Private Use Area.
constexpr char32_t kBeyondBmp = 0x1018A; // Tabler's font keeps counting past U+FFFF.

// DS-31: names in source code are checked while compiling. These would not build
// with a misspelt name or a "-filled" one.
static_assert(glyphs::glyph("settings").codepoint != 0);
static_assert(glyphs::glyph("a-b").codepoint == kTablerAB);
static_assert(glyphs::find_glyph("no-such-glyph") == std::nullopt);

TEST_CASE("the table comes from the bundled font", "[glyphs]") {
  // The owner-supplied assets/tabler.ttf names its own family.
  CHECK_FALSE(glyphs::kFontFamily.empty());
  // Tabler has thousands of outline icons; a handful would mean the font was misread.
  CHECK(glyphs::kCount > 4000);
}

TEST_CASE("the table is sorted and free of duplicates", "[glyphs]") {
  // find_glyph() is a binary search, so this is what makes every lookup correct.
  const auto& table = glyphs::detail::kTable;
  for (std::size_t i = 1; i < table.size(); ++i) {
    INFO(table[i].name);
    REQUIRE(table[i - 1].name < table[i].name);
  }
}

TEST_CASE("every entry can be found again", "[glyphs]") {
  for (const glyphs::detail::Entry& entry : glyphs::detail::kTable) {
    INFO(entry.name);
    REQUIRE(glyphs::find_glyph(entry.name) == entry.codepoint);
  }
}

TEST_CASE("run-time lookup reports unknown names", "[glyphs]") {
  CHECK(glyphs::find_glyph("settings").has_value());
  CHECK_FALSE(glyphs::find_glyph("").has_value());
  CHECK_FALSE(glyphs::find_glyph("Settings").has_value()); // Names are lower case.
  CHECK_FALSE(glyphs::find_glyph("settings ").has_value());
  CHECK_FALSE(glyphs::find_glyph("definitely-not-a-tabler-icon").has_value());
}

TEST_CASE("only outline glyphs are in the table", "[glyphs]") {
  // DS-32. The font also carries "-filled" variants; the generator leaves them out.
  for (const glyphs::detail::Entry& entry : glyphs::detail::kTable) {
    INFO(entry.name);
    REQUIRE_FALSE(entry.name.ends_with("-filled"));
  }
  CHECK(glyphs::find_glyph("star").has_value());
  CHECK_FALSE(glyphs::find_glyph("star-filled").has_value());
}

TEST_CASE("the glyphs the components use exist", "[glyphs]") {
  for (const char* name :
       {"minus", "plus", "x", "check", "chevron-down", "grip-vertical", "eye", "eye-off", "search", "settings", "inbox",
        "alert-triangle", "bell"}) {
    INFO(name);
    CHECK(glyphs::find_glyph(name).has_value());
  }
}

TEST_CASE("codepoints encode as UTF-8", "[glyphs]") {
  CHECK(glyphs::to_utf8(U'A') == "A");
  CHECK(glyphs::to_utf8(kLatinSmallEAcute) == "\xC3\xA9");  // Two bytes.
  CHECK(glyphs::to_utf8(kTablerAB) == "\xEE\xB0\xB6");      // Three bytes.
  CHECK(glyphs::to_utf8(kBeyondBmp) == "\xF0\x90\x86\x8A"); // Four bytes.
  CHECK(glyphs::to_utf8(glyphs::glyph("a-b")) == "\xEE\xB0\xB6");
}
