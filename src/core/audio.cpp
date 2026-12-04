#include "core/audio.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>

namespace shelly::audio {

  int percent(double level) { return static_cast<int>(std::lround(std::max(0.0, level) * 100.0)); }

  glyphs::Glyph output_glyph(double level, bool muted, bool headphones) {
    if (muted || percent(level) == 0) {
      return headphones ? glyphs::glyph("headset-off") : glyphs::glyph("volume-off");
    }
    if (headphones) {
      return glyphs::glyph("headset"); // One glyph at every level: the headset has no waves.
    }
    // The raw level, not the rounded percentage, as the reference compares it.
    return level < 0.4 ? glyphs::glyph("volume-2") : glyphs::glyph("volume");
  }

  glyphs::Glyph input_glyph(double level, bool muted) {
    return muted || percent(level) == 0 ? glyphs::glyph("microphone-off") : glyphs::glyph("microphone");
  }

  bool is_headphones(std::string_view form_factor, std::string_view port_type, std::string_view route_name) {
    if (form_factor == "headphone" || form_factor == "headset" || form_factor == "hands-free") {
      return true;
    }
    if (port_type == "headphones" || port_type == "headset" || port_type == "handsfree") {
      return true;
    }
    std::string name{route_name};
    std::ranges::transform(name, name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name.find("headphone") != std::string::npos || name.find("headset") != std::string::npos;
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
