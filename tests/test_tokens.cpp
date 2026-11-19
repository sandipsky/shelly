#include "core/color.hpp"
#include "core/config/schema.hpp"
#include "core/tokens.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>

using shelly::Rgba;
namespace tokens = shelly::tokens;

TEST_CASE("the mirror carries the surface values of DS-11", "[tokens]") {
  CHECK(tokens::surface == Rgba{0x0B, 0x0B, 0x0E, 0xFF});
  CHECK(tokens::surface_container_low == Rgba{0x11, 0x11, 0x15, 0xFF});
  CHECK(tokens::surface_container == Rgba{0x17, 0x17, 0x1C, 0xFF});
  CHECK(tokens::surface_container_high == Rgba{0x1E, 0x1E, 0x24, 0xFF});
  CHECK(tokens::outline_variant == Rgba{0x2A, 0x2A, 0x33, 0xFF});
  CHECK(tokens::on_surface == Rgba{0xEC, 0xEC, 0xF1, 0xFF});
  CHECK(tokens::on_surface_variant == Rgba{0x9C, 0x9C, 0xA8, 0xFF});
  CHECK(tokens::scrim == Rgba{0, 0, 0, 128}); // Black at 50 %.
}

TEST_CASE("the accents are the reference's default dark palette", "[tokens]") {
  // Copied from src/theme/builtin_palettes.cpp, "Noctalia" .dark, in the v5.5.0 checkout (DS-11).
  CHECK(tokens::primary == *shelly::parse_hex_color("#f7e9a8"));
  CHECK(tokens::on_primary == *shelly::parse_hex_color("#302c1e"));
  CHECK(tokens::secondary == *shelly::parse_hex_color("#b3b8ed"));
  CHECK(tokens::on_secondary == *shelly::parse_hex_color("#252740"));
  CHECK(tokens::tertiary == *shelly::parse_hex_color("#a0ddc0"));
  CHECK(tokens::on_tertiary == *shelly::parse_hex_color("#1d3029"));
  CHECK(tokens::error == *shelly::parse_hex_color("#ed8296"));
  CHECK(tokens::on_error == *shelly::parse_hex_color("#3b2029"));
  CHECK(tokens::hover == *shelly::parse_hex_color("#a0ddc0"));
  CHECK(tokens::on_hover == *shelly::parse_hex_color("#1d3029"));
}

TEST_CASE("the scales match the token table of 4.2", "[tokens]") {
  CHECK(tokens::space_1 == 4);
  CHECK(tokens::space_2 == 8);
  CHECK(tokens::space_3 == 12);
  CHECK(tokens::space_4 == 16);
  CHECK(tokens::space_6 == 24);
  CHECK(tokens::space_8 == 32);

  CHECK(tokens::radius_sm == 6);
  CHECK(tokens::radius_md == 8);
  CHECK(tokens::radius_lg == 12);
  CHECK(tokens::radius_xl == 16);
  CHECK(tokens::border_width == 1);

  CHECK(tokens::font_size_caption == 11);
  CHECK(tokens::font_size_body == 13);
  CHECK(tokens::font_size_title == 15);
  CHECK(tokens::font_size_heading == 20);
  CHECK(tokens::font_weight_regular == 400);
  CHECK(tokens::font_weight_medium == 500);
  CHECK(tokens::font_weight_semibold == 600);
  CHECK(tokens::font_weight_bold == 700);

  CHECK(tokens::icon_size_panel == 18);
  CHECK(tokens::icon_size_large == 24);

  CHECK(tokens::motion_hover_ms == 120);
  CHECK(tokens::motion_popup_ms == 180);
  CHECK(tokens::motion_bar_ms == 200);
  CHECK(tokens::motion_page_ms == 240);
  CHECK(tokens::motion_popup_slide == 8);
}

TEST_CASE("every size sits on the 4 px grid or is a deliberate exception", "[tokens]") {
  // DS-53: everything aligns to the 4 px grid.
  for (const int value :
       {tokens::space_1, tokens::space_2, tokens::space_3, tokens::space_4, tokens::space_6, tokens::space_8,
        tokens::control_height, tokens::control_height_small, tokens::control_height_large, tokens::row_min_height,
        tokens::switch_width, tokens::switch_height, tokens::slider_thumb, tokens::slider_track,
        tokens::progress_height, tokens::swatch_size, tokens::icon_size_large, tokens::icon_size_hero}) {
    INFO(value);
    CHECK(value % 4 == 0);
  }
}

TEST_CASE("text meets 4.5:1 on every surface it sits on", "[tokens]") {
  // DS-11, DS-53, NFR-06.
  const std::pair<const char*, Rgba> surfaces[] = {
      {"surface", tokens::surface},
      {"surface_container_low", tokens::surface_container_low},
      {"surface_container", tokens::surface_container},
      {"surface_container_high", tokens::surface_container_high},
  };
  const std::pair<const char*, Rgba> texts[] = {
      {"on_surface", tokens::on_surface}, {"on_surface_variant", tokens::on_surface_variant},
      {"primary", tokens::primary},       {"secondary", tokens::secondary},
      {"tertiary", tokens::tertiary},     {"error", tokens::error},
  };
  for (const auto& [surface_name, surface] : surfaces) {
    for (const auto& [text_name, text] : texts) {
      INFO(text_name << " on " << surface_name);
      CHECK(shelly::contrast_ratio(text, surface) >= 4.5);
    }
  }

  // NFR-06: an empty workspace's label in the Minimal style (the default) is the empty
  // colour (secondary by default) at reduced strength, on the bar's default colour.
  const auto blend = [](Rgba over, Rgba under, double alpha) {
    const auto mix = [alpha](std::uint8_t a, std::uint8_t b) {
      return static_cast<std::uint8_t>(std::lround(alpha * a + (1.0 - alpha) * b));
    };
    return Rgba{mix(over.r, under.r), mix(over.g, under.g), mix(over.b, under.b), 255};
  };
  CHECK(
      shelly::contrast_ratio(
          blend(tokens::secondary, tokens::surface, tokens::workspace_empty_label_opacity), tokens::surface
      )
      >= 4.5
  );

  // Text on the filled accents.
  CHECK(shelly::contrast_ratio(tokens::on_primary, tokens::primary) >= 4.5);
  CHECK(shelly::contrast_ratio(tokens::on_secondary, tokens::secondary) >= 4.5);
  CHECK(shelly::contrast_ratio(tokens::on_tertiary, tokens::tertiary) >= 4.5);
  CHECK(shelly::contrast_ratio(tokens::on_error, tokens::error) >= 4.5);
  CHECK(shelly::contrast_ratio(tokens::on_hover, tokens::hover) >= 4.5);
}

TEST_CASE("roles resolve by the names config values use", "[tokens]") {
  CHECK(tokens::color_for_role("primary") == tokens::primary);
  CHECK(tokens::color_for_role("surface_container") == tokens::surface_container);
  CHECK(tokens::color_for_role("on_surface_variant") == tokens::on_surface_variant);

  CHECK_FALSE(tokens::color_for_role("").has_value());
  CHECK_FALSE(tokens::color_for_role("mauve").has_value());
  // GNOME accents are only reachable through their "gnome:" spelling.
  CHECK_FALSE(tokens::color_for_role("gnome_blue").has_value());
  CHECK_FALSE(tokens::color_for_role("blue").has_value());
  CHECK_FALSE(tokens::color_for_role("gnome:primary").has_value());
}

TEST_CASE("the GNOME accents are the values of Appendix C", "[tokens]") {
  const std::pair<const char*, const char*> accents[] = {
      {"gnome:blue", "#3584e4"},   {"gnome:teal", "#2190a4"},   {"gnome:green", "#3a944a"},
      {"gnome:yellow", "#c88800"}, {"gnome:orange", "#ed5b00"}, {"gnome:red", "#e62d42"},
      {"gnome:pink", "#d56199"},   {"gnome:purple", "#9141ac"}, {"gnome:slate", "#6f8396"},
  };
  for (const auto& [role, hex] : accents) {
    INFO(role);
    CHECK(tokens::color_for_role(role) == shelly::parse_hex_color(hex));
  }
}

TEST_CASE("every workspace colour the schema offers has a token", "[tokens][config]") {
  // WS-15: the dropdown's choices and the palette cannot drift apart.
  const shelly::config::Setting* setting = shelly::config::Schema::instance().find("widget.workspaces.focused_color");
  REQUIRE(setting != nullptr);
  REQUIRE(setting->choices.size() == 17); // Eight roles and nine GNOME accents.
  for (const shelly::config::Choice& choice : setting->choices) {
    INFO(choice.value);
    CHECK(tokens::color_for_role(choice.value).has_value());
  }
}
