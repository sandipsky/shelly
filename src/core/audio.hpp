#pragma once

#include "core/glyphs.hpp"

#include <string>
#include <string_view>

// The pure part of the audio feature (AUD-01 to AUD-04; docs/parity/audio.md): what the
// widget and popup show for a level, and where a scroll goes. Unit-tested.
//
// Levels are on the reference's perceptual ("cubic") scale, 0 to 1 for 0 to 100 %:
// PipeWire's linear channel volume is the level cubed.
namespace shelly::audio {

  // AUD-02: one wheel step.
  inline constexpr double kScrollStep = 0.05;
  // Steps in the same direction within this long build on the level the last step asked
  // for rather than on what PipeWire has reported back since, so a quick run of wheel
  // notches is not undone by the echoes of its own writes (the reference's hold window).
  inline constexpr int kScrollHoldMs = 800;

  // round(max(0, level) * 100), half away from zero, as the reference.
  [[nodiscard]] int percent(double level);

  // The reference's audio glyphs (src/pipewire/audio_glyphs.cpp), as font names. On
  // headphones the output is a headset instead (AUD-05): `headset`, or `headset-off`
  // where the speaker would be `volume-off`.
  [[nodiscard]] glyphs::Glyph output_glyph(double level, bool muted, bool headphones = false);
  [[nodiscard]] glyphs::Glyph input_glyph(double level, bool muted);

  // Where a scroll of `steps` (positive is up, louder) takes the level `base` (AUD-02):
  // 5 % a step, never above 100 %. A scroll up never lowers a level that another program
  // set above 100 %; a scroll down from there lands at 100 % at most.
  [[nodiscard]] double scroll_target(double base, int steps);

  // AUD-05: whether the default output is worn on the head, wired, USB or Bluetooth.
  // `form_factor` is its device's device.form-factor; `port_type` and `route_name` are
  // the port.type and name of the device's active route for it. Any of: a form factor of
  // headphone, headset or hands-free (Bluetooth, USB headsets); a port type of headphones,
  // headset or handsfree (the jack, Bluetooth); a route named for headphones or a headset
  // (UCM cards, which may not type their ports).
  [[nodiscard]] bool
  is_headphones(std::string_view form_factor, std::string_view port_type, std::string_view route_name);

  // A node's name as the reference shows it: node.description, else node.nick, else
  // node.name.
  [[nodiscard]] std::string device_label(std::string_view description, std::string_view nick, std::string_view name);

  // §6.3: "output device and level, or Muted", on one line (DS-41).
  [[nodiscard]] std::string output_tooltip(bool has_device, std::string_view device, double level, bool muted);

} // namespace shelly::audio
