#include "services/system_font.hpp"
#include "support.hpp"

#include <catch2/catch_test_macros.hpp>
#include <filesystem>

using shelly::services::font_to_apply;
using shelly::services::FontName;
using shelly::services::format_font_name;
using shelly::services::parse_font_name;

TEST_CASE("font-name splits into family and size", "[system-font]") {
  // APP-03: "<family> <size>".
  CHECK(parse_font_name("Cantarell 11") == FontName{"Cantarell", 11.0});
  CHECK(parse_font_name("Noto Sans 10.5") == FontName{"Noto Sans", 10.5});
  CHECK(parse_font_name("  Inter Variable   12 ") == FontName{"Inter Variable", 12.0});
  CHECK(parse_font_name("DejaVu Sans, 9") == FontName{"DejaVu Sans", 9.0});

  CHECK_FALSE(parse_font_name("Cantarell").has_value());
  CHECK_FALSE(parse_font_name("11").has_value());
  CHECK_FALSE(parse_font_name("Cantarell large").has_value());
  CHECK_FALSE(parse_font_name("Cantarell 0").has_value());
  CHECK_FALSE(parse_font_name("").has_value());
}

TEST_CASE("font-name is written as family and size", "[system-font]") {
  CHECK(format_font_name({"Inter", 11.0}) == "Inter 11");
  CHECK(format_font_name({"Noto Sans", 10.5}) == "Noto Sans 10.5");
}

TEST_CASE("the configured family and size replace only their own part", "[system-font]") {
  const FontName current{"Cantarell", 11.0};

  // APP-04: nothing is written while both are left as they are.
  CHECK_FALSE(font_to_apply("", 0, current).has_value());

  CHECK(font_to_apply("Inter", 0, current) == FontName{"Inter", 11.0});
  CHECK(font_to_apply("", 13, current) == FontName{"Cantarell", 13.0});
  CHECK(font_to_apply("Inter", 13, current) == FontName{"Inter", 13.0});

  // Nothing to do when the system already has it.
  CHECK_FALSE(font_to_apply("Cantarell", 11, current).has_value());
  CHECK_FALSE(font_to_apply("Cantarell", 0, current).has_value());
}

TEST_CASE("at start-up only a changed configuration is applied", "[system-font]") {
  // D120: a font chosen in another tool since the last change stays; a change made while
  // the shell was stopped is applied.
  using shelly::services::apply_at_start;
  using shelly::services::ConfiguredFont;
  const ConfiguredFont inter{"Inter", 11};

  CHECK_FALSE(apply_at_start(inter, inter));
  CHECK(apply_at_start(inter, ConfiguredFont{"Inter", 12}));
  CHECK(apply_at_start(inter, ConfiguredFont{"Cantarell", 11}));

  // Nothing applied yet: anything configured is new, "leave it alone" is not.
  CHECK(apply_at_start(inter, std::nullopt));
  CHECK_FALSE(apply_at_start(ConfiguredFont{}, std::nullopt));
  // Back to "leave it alone" counts as a change, but applying it touches nothing.
  CHECK(apply_at_start(ConfiguredFont{}, inter));
}

TEST_CASE("the applied font survives a save and a load", "[system-font]") {
  using shelly::services::ConfiguredFont;
  using shelly::services::load_applied_font;
  using shelly::services::save_applied_font;
  const shelly::test::TempDir dir;
  const std::filesystem::path file = dir.path() / "state" / "system-font.ini";

  CHECK_FALSE(load_applied_font(file).has_value());
  REQUIRE(save_applied_font(file, ConfiguredFont{"Noto Sans; \"Display\"", 12}));
  CHECK(load_applied_font(file) == ConfiguredFont{"Noto Sans; \"Display\"", 12});
  REQUIRE(save_applied_font(file, ConfiguredFont{}));
  CHECK(load_applied_font(file) == ConfiguredFont{});

  const auto permissions = std::filesystem::status(file).permissions();
  CHECK((permissions & std::filesystem::perms::others_all) == std::filesystem::perms::none);
}

TEST_CASE("an unreadable system font is replaced only when both parts are set", "[system-font]") {
  CHECK_FALSE(font_to_apply("Inter", 0, std::nullopt).has_value());
  CHECK_FALSE(font_to_apply("", 12, std::nullopt).has_value());
  CHECK(font_to_apply("Inter", 12, std::nullopt) == FontName{"Inter", 12.0});
}
