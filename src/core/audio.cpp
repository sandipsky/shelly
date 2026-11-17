#include "core/audio.hpp"

#include <algorithm>
#include <cmath>
#include <format>

namespace shelly::audio {

  int percent(double level) { return static_cast<int>(std::lround(std::max(0.0, level) * 100.0)); }

  glyphs::Glyph output_glyph(double level, bool muted) {
    if (muted || percent(level) == 0) {
      return glyphs::glyph("volume-off");
    }
    // The raw level, not the rounded percentage, as the reference compares it.
    return level < 0.4 ? glyphs::glyph("volume-2") : glyphs::glyph("volume");
  }

  glyphs::Glyph input_glyph(double level, bool muted) {
    return muted || percent(level) == 0 ? glyphs::glyph("microphone-off") : glyphs::glyph("microphone");
  }

  double scroll_target(double base, int steps) {
    base = std::max(0.0, base);
    if (steps > 0) {
      if (base >= 1.0) {
        return base; // Already at or above the cap: up never lowers it.
      }
      return std::min(1.0, base + kScrollStep * steps);
    }
    if (steps < 0) {
      return std::clamp(base + kScrollStep * steps, 0.0, 1.0);
    }
    return base;
  }

  std::string device_label(std::string_view description, std::string_view nick, std::string_view name) {
    if (!description.empty()) {
      return std::string{description};
    }
    if (!nick.empty()) {
      return std::string{nick};
    }
    return std::string{name};
  }

  std::string output_tooltip(bool has_device, std::string_view device, double level, bool muted) {
    if (!has_device) {
      return "No output device";
    }
    if (muted) {
      return std::format("{} · Muted", device);
    }
    return std::format("{} · {} %", device, percent(level));
  }

} // namespace shelly::audio
