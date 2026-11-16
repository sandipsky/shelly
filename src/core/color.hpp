#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace shelly {

  // An sRGB colour with straight (non-premultiplied) alpha.
  struct Rgba {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    constexpr bool operator==(const Rgba&) const = default;
  };

  // Accepts "#RGB" and "#RRGGBB", case-insensitive. Alpha is never part of a
  // configured colour: opacity is a separate setting (BAR-03).
  [[nodiscard]] std::optional<Rgba> parse_hex_color(std::string_view text);

  // "#RRGGBB", upper case. Alpha is dropped.
  [[nodiscard]] std::string to_hex(Rgba color);

  // "rgba(r, g, b, a)" for CSS, with alpha as a 0..1 fraction.
  [[nodiscard]] std::string to_css(Rgba color);

  // WCAG 2.x relative luminance (0 = black, 1 = white) and contrast ratio (1 to 21).
  [[nodiscard]] double relative_luminance(Rgba color);
  [[nodiscard]] double contrast_ratio(Rgba a, Rgba b);

  // Whichever of `light` and `dark` contrasts more with `background`. Used where a
  // foreground has to follow a user-chosen background (BAR-04, WS-13).
  [[nodiscard]] Rgba readable_on(Rgba background, Rgba light, Rgba dark);

} // namespace shelly
