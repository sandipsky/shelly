#pragma once

#include "core/glyphs.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

// The pure part of the OSD (OSD-01 to OSD-04; docs/parity/osd.md): what each kind shows,
// and when a change in a service is worth showing. The services and the OSD surface are
// elsewhere; times come from the caller, so the rules can be tested (TEST-01).
//
// Ported from the reference's src/shell/osd/audio_osd.cpp, brightness_osd.cpp,
// lock_keys_osd.cpp and src/app/application_internal.h, Noctalia 5.5.0,
// Copyright (c) 2026 noctalia-dev, MIT licence (THIRD_PARTY_NOTICES.md).
namespace shelly::osd {

  // The kinds Shelly keeps (OSD-02), each gated by its [osd.kinds] key.
  enum class Kind { VolumeOutput, VolumeInput, Brightness, Bluetooth, PowerProfile, NightLight, Dnd, LockKeys };

  // The [osd.kinds] key that switches a kind on and off; "volume" gates both audio kinds too.
  [[nodiscard]] std::string_view kind_key(Kind kind);

  // One OSD's content.
  struct Content {
    Kind kind = Kind::VolumeOutput;
    glyphs::Glyph glyph = glyphs::glyph("volume");
    std::string text;
    std::optional<double> level; // 0 to 1 for the bar; nothing for a text OSD.
    bool inactive = false;       // Muted or off: dimmed.
    bool over_limit = false;     // Above 100 %: in the error colour.

    bool operator==(const Content&) const = default;
  };

  // "45 %", as the bar writes percentages (D125).
  [[nodiscard]] std::string percent_text(double level);

  // `headphones`: the output is a headset, and shows its glyph (AUD-05).
  [[nodiscard]] Content volume_content(bool input, double level, bool muted, bool headphones = false);
  // The default device changed: its name (docs/parity/osd.md, point 8).
  [[nodiscard]] Content device_content(bool input, const std::string& name, bool muted, bool headphones = false);
  [[nodiscard]] Content brightness_content(double level);
  [[nodiscard]] Content bluetooth_content(bool powered);
  [[nodiscard]] Content power_profile_content(const std::string& profile);
  [[nodiscard]] Content dnd_content(bool on);
  // `night`: the schedule says night now (docs/parity/nightlight.md, point 5).
  [[nodiscard]] Content night_light_content(bool enabled, bool forced, bool night);

  enum class LockKey { Caps, Num, Scroll };
  [[nodiscard]] Content lock_key_content(LockKey key, bool on);

  // ---- Audio --------------------------------------------------------------------------------------

  // The reference's AudioOsd rules: nothing for 2 s after the first connection; a level
  // change of more than 0.003 or a mute change shows; a new default device shows its name;
  // input OSDs wait 500 ms after an output OSD and 400 ms after the output device changed.
  class AudioTracker {
  public:
    struct Device {
      bool present = false;
      std::uint32_t id = 0;
      std::string label;
      double level = 0.0;
      bool muted = false;
      bool headphones = false; // Only the glyph: plugging headphones in shows nothing (AUD-05).
    };

    static constexpr std::int64_t kSettleMs = 2000;
    static constexpr std::int64_t kInputHoldAfterOutputMs = 500;
    static constexpr std::int64_t kInputHoldAfterSwitchMs = 400;
    static constexpr double kEpsilon = 0.003;

    // The audio service is (or is no longer) connected.
    void set_connected(bool connected, std::int64_t now_ms);

    // A change from the service. Returns what to show, if anything.
    std::optional<Content> update(const Device& output, const Device& input, std::int64_t now_ms);

    // Shelly itself wrote this level (a scroll, a slider): shown at once, and its echo
    // from PipeWire then shows nothing new.
    std::optional<Content> preview(bool input, const Device& device, std::int64_t now_ms);

  private:
    bool connected_ = false;
    std::int64_t settle_until_ms_ = 0;
    std::int64_t hold_input_until_ms_ = 0;
    std::optional<Device> output_;
    std::optional<Device> input_;
  };

  // ---- Brightness ----------------------------------------------------------------------------------

  // Whole percentages per output; a change of one shows it. A new output is taken silently.
  class BrightnessTracker {
  public:
    std::optional<Content> update(const std::map<std::string, double>& levels);

  private:
    std::map<std::string, int> percents_;
  };

  // ---- On/off states -------------------------------------------------------------------------------

  // Bluetooth power, the power profile, Do Not Disturb: the first value is a baseline; each
  // change after it shows (OSD-04: whoever changed it).
  template <typename T> class ChangeTracker {
  public:
    // True when `value` differs from the last one seen (never for the first).
    bool update(const T& value) {
      const bool changed = last_.has_value() && *last_ != value;
      last_ = value;
      return changed;
    }
    void reset() { last_.reset(); }

  private:
    std::optional<T> last_;
  };

  // Caps, Num and Scroll Lock; several changes at once show one, Caps first.
  struct LockState {
    bool caps = false;
    bool num = false;
    bool scroll = false;

    bool operator==(const LockState&) const = default;
  };

  class LockKeysTracker {
  public:
    std::optional<Content> update(const LockState& state);
    void reset() { last_.reset(); }

  private:
    std::optional<LockState> last_;
  };

} // namespace shelly::osd
