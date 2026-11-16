#include "core/color.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;
using shelly::Rgba;

TEST_CASE("hex colours parse in both lengths", "[color]") {
  CHECK(shelly::parse_hex_color("#0B0B0E") == Rgba{0x0B, 0x0B, 0x0E, 0xFF});
  CHECK(shelly::parse_hex_color("#0b0b0e") == Rgba{0x0B, 0x0B, 0x0E, 0xFF});
  CHECK(shelly::parse_hex_color("#fff") == Rgba{0xFF, 0xFF, 0xFF, 0xFF});
  CHECK(shelly::parse_hex_color("#A1c") == Rgba{0xAA, 0x11, 0xCC, 0xFF});
}

TEST_CASE("anything else is not a colour", "[color]") {
  // Alpha is never part of a configured colour: opacity is its own setting (BAR-03).
  for (const char* text : {"", "#", "0B0B0E", "#0B0B0", "#0B0B0E80", "#GGGGGG", "red", "rgb(0,0,0)", " #000000"}) {
    INFO(text);
    CHECK_FALSE(shelly::parse_hex_color(text).has_value());
  }
}

TEST_CASE("colours print as upper-case hex and as CSS", "[color]") {
  CHECK(shelly::to_hex(Rgba{0x0B, 0x0B, 0x0E, 0xFF}) == "#0B0B0E");
  CHECK(shelly::to_hex(Rgba{0xFF, 0x00, 0xAB, 0x10}) == "#FF00AB");
  CHECK(shelly::to_css(Rgba{0, 0, 0, 255}) == "rgba(0, 0, 0, 1.000)");
  CHECK(shelly::to_css(Rgba{255, 128, 0, 0}) == "rgba(255, 128, 0, 0.000)");
}

TEST_CASE("contrast follows WCAG", "[color]") {
  const Rgba black{0, 0, 0, 255};
  const Rgba white{255, 255, 255, 255};

  CHECK(shelly::relative_luminance(black) == Approx(0.0));
  CHECK(shelly::relative_luminance(white) == Approx(1.0));
  CHECK(shelly::contrast_ratio(black, white) == Approx(21.0));
  CHECK(shelly::contrast_ratio(white, black) == Approx(21.0)); // Order does not matter.
  CHECK(shelly::contrast_ratio(white, white) == Approx(1.0));
  // A published reference pair: #767676 on white is the classic 4.54:1.
  CHECK(shelly::contrast_ratio(Rgba{0x76, 0x76, 0x76, 255}, white) == Approx(4.54).margin(0.01));
}

TEST_CASE("the readable foreground is the one with more contrast", "[color]") {
  // BAR-04: text and icons switch between light and dark against the bar colour.
  const Rgba light{0xEC, 0xEC, 0xF1, 255};
  const Rgba dark{0x0B, 0x0B, 0x0E, 255};

  CHECK(shelly::readable_on(Rgba{0x0B, 0x0B, 0x0E, 255}, light, dark) == light);
  CHECK(shelly::readable_on(Rgba{0xFF, 0xFF, 0xFF, 255}, light, dark) == dark);
  CHECK(shelly::readable_on(Rgba{0xF7, 0xE9, 0xA8, 255}, light, dark) == dark);  // The pale primary.
  CHECK(shelly::readable_on(Rgba{0x35, 0x84, 0xE4, 255}, light, dark) == dark);  // GNOME blue.
  CHECK(shelly::readable_on(Rgba{0x91, 0x41, 0xAC, 255}, light, dark) == light); // GNOME purple.
}
