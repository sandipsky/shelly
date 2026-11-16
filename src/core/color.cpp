#include "core/color.hpp"

#include <cmath>
#include <format>

namespace shelly {

  namespace {

    int hex_digit(char c) {
      if (c >= '0' && c <= '9') {
        return c - '0';
      }
      if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
      }
      if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
      }
      return -1;
    }

    double linear_channel(std::uint8_t value) {
      const double s = static_cast<double>(value) / 255.0;
      return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
    }

  } // namespace

  std::optional<Rgba> parse_hex_color(std::string_view text) {
    if (text.empty() || text.front() != '#') {
      return std::nullopt;
    }
    text.remove_prefix(1);
    if (text.size() != 3 && text.size() != 6) {
      return std::nullopt;
    }

    int digits[6] = {};
    for (std::size_t i = 0; i < text.size(); ++i) {
      digits[i] = hex_digit(text[i]);
      if (digits[i] < 0) {
        return std::nullopt;
      }
    }

    const auto byte = [](int high, int low) { return static_cast<std::uint8_t>(high * 16 + low); };
    if (text.size() == 3) {
      return Rgba{byte(digits[0], digits[0]), byte(digits[1], digits[1]), byte(digits[2], digits[2]), 255};
    }
    return Rgba{byte(digits[0], digits[1]), byte(digits[2], digits[3]), byte(digits[4], digits[5]), 255};
  }

  std::string to_hex(Rgba color) { return std::format("#{:02X}{:02X}{:02X}", color.r, color.g, color.b); }

  std::string to_css(Rgba color) {
    return std::format("rgba({}, {}, {}, {:.3f})", color.r, color.g, color.b, static_cast<double>(color.a) / 255.0);
  }

  double relative_luminance(Rgba color) {
    return 0.2126 * linear_channel(color.r) + 0.7152 * linear_channel(color.g) + 0.0722 * linear_channel(color.b);
  }

  double contrast_ratio(Rgba a, Rgba b) {
    const double la = relative_luminance(a);
    const double lb = relative_luminance(b);
    const double lighter = la > lb ? la : lb;
    const double darker = la > lb ? lb : la;
    return (lighter + 0.05) / (darker + 0.05);
  }

  Rgba readable_on(Rgba background, Rgba light, Rgba dark) {
    return contrast_ratio(background, light) >= contrast_ratio(background, dark) ? light : dark;
  }

} // namespace shelly
