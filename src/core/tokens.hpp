#pragma once

#include "tokens_generated.hpp" // Generated at build time from data/css/tokens.css (DS-10).

#include <optional>
#include <string_view>

// The design tokens for code that cannot use CSS (GL, Cairo drawing).
namespace shelly::tokens {

  // The colour for a role as config values name it: "primary", "surface_container",
  // or "gnome:blue" for the GNOME accents (WS-15, Appendix C).
  [[nodiscard]] constexpr std::optional<Rgba> color_for_role(std::string_view role) {
    constexpr std::string_view kGnomePrefix = "gnome:";
    const bool gnome = role.starts_with(kGnomePrefix);
    if (gnome) {
      role.remove_prefix(kGnomePrefix.size());
    }
    for (const NamedColor& color : kColors) {
      constexpr std::string_view kGnomeToken = "gnome_";
      const bool is_gnome_token = color.name.starts_with(kGnomeToken);
      if (gnome != is_gnome_token) {
        continue;
      }
      const std::string_view name = is_gnome_token ? color.name.substr(kGnomeToken.size()) : color.name;
      if (name == role) {
        return color.value;
      }
    }
    return std::nullopt;
  }

} // namespace shelly::tokens
