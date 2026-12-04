#include "core/osd.hpp"

#include "core/audio.hpp"

#include <algorithm>
#include <cmath>
#include <format>

namespace shelly::osd {

  std::string_view kind_key(Kind kind) {
    switch (kind) {
    case Kind::VolumeOutput:
      return "volume_output";
    case Kind::VolumeInput:
      return "volume_input";
    case Kind::Brightness:
      return "brightness";
    case Kind::Bluetooth:
      return "bluetooth";
    case Kind::PowerProfile:
      return "power_profile";
    case Kind::NightLight:
      return "nightlight";
    case Kind::Dnd:
      return "dnd";
    case Kind::LockKeys:
      return "lock_keys";
    }
    return "";
  }

  std::string percent_text(double level) { return std::format("{} %", audio::percent(level)); }

  Content volume_content(bool input, double level, bool muted, bool headphones) {
    Content content;
    content.kind = input ? Kind::VolumeInput : Kind::VolumeOutput;
    content.glyph = input ? audio::input_glyph(level, muted) : audio::output_glyph(level, muted, headphones);
    content.text = percent_text(level);
    content.level = std::clamp(level, 0.0, 1.0);
    content.inactive = muted;
    content.over_limit = audio::percent(level) > 100;
    return content;
  }

  Content device_content(bool input, const std::string& name, bool muted, bool headphones) {
    Content content;
    content.kind = input ? Kind::VolumeInput : Kind::VolumeOutput;
    content.glyph = input ? audio::input_glyph(1.0, muted) : audio::output_glyph(1.0, muted, headphones);
    content.text = name;
    content.inactive = muted;
    return content;
  }

  Content brightness_content(double level) {
    Content content;
    content.kind = Kind::Brightness;
    // The reference's filled glyphs, as their outline forms (DS-32; docs/parity/osd.md, point 5).
    content.glyph = level < 0.4 ? glyphs::glyph("brightness-down") : glyphs::glyph("brightness-up");
    content.text = percent_text(level);
    content.level = std::clamp(level, 0.0, 1.0);
    return content;
  }

  Content bluetooth_content(bool powered) {
    Content content;
    content.kind = Kind::Bluetooth;
    content.glyph = powered ? glyphs::glyph("bluetooth") : glyphs::glyph("bluetooth-off");
    content.text = powered ? "Bluetooth On" : "Bluetooth Off";
    content.inactive = !powered;
    return content;
  }

  Content power_profile_content(const std::string& profile) {
    Content content;
    content.kind = Kind::PowerProfile;
    if (profile == "performance") {
      content.glyph = glyphs::glyph("gauge");
      content.text = "Performance";
    } else if (profile == "power-saver") {
      content.glyph = glyphs::glyph("leaf");
      content.text = "Power Saver";
    } else {
      content.glyph = glyphs::glyph("scale");
      content.text = profile == "balanced" ? "Balanced" : profile;
    }
    return content;
  }

  // The reference's nightLightOsdContent, except that off says off even with force on:
  // force applies only while night light is on (docs/parity/nightlight.md, point 5).
  Content night_light_content(bool enabled, bool forced, bool night) {
    Content content;
    content.kind = Kind::NightLight;
    if (!enabled) {
      content.glyph = glyphs::glyph("moon-off");
      content.text = "Night Light Off";
      content.inactive = true;
    } else if (forced) {
      content.glyph = glyphs::glyph("moon-stars");
      content.text = "Always On";
    } else {
      content.glyph = glyphs::glyph("moon");
      content.text = night ? "Running" : "Scheduled";
    }
    return content;
  }

  Content dnd_content(bool on) {
    Content content;
    content.kind = Kind::Dnd;
    content.glyph = on ? glyphs::glyph("bell-off") : glyphs::glyph("bell");
    content.text = on ? "DND On" : "DND Off";
    content.inactive = !on;
    return content;
  }

  Content lock_key_content(LockKey key, bool on) {
    Content content;
    content.kind = Kind::LockKeys;
    content.glyph = glyphs::glyph("keyboard");
    const char* name = key == LockKey::Caps ? "Caps Lock" : (key == LockKey::Num ? "Num Lock" : "Scroll Lock");
    content.text = std::format("{} {}", name, on ? "On" : "Off");
    content.inactive = !on;
    return content;
  }

  // ---- Audio ------------------------------------------------------------------------------------

  void AudioTracker::set_connected(bool connected, std::int64_t now_ms) {
    if (connected && !connected_) {
      settle_until_ms_ = now_ms + kSettleMs;
    }
    if (!connected) {
      output_.reset();
      input_.reset();
    }
    connected_ = connected;
  }

  std::optional<Content> AudioTracker::update(const Device& output, const Device& input, std::int64_t now_ms) {
    if (!connected_) {
      return std::nullopt;
    }
    const bool settling = now_ms < settle_until_ms_;
    const auto moved = [](const Device& before, const Device& after) {
      return std::abs(after.level - before.level) > kEpsilon || after.muted != before.muted;
    };
    const auto switched = [](const std::optional<Device>& before, const Device& after) {
      return after.present && (!before || !before->present || before->id != after.id);
    };

    std::optional<Content> shown;
    if (output_) {
      if (output_->present && !output.present) {
        // The default output went away: nothing to show, and the input waits.
        hold_input_until_ms_ = now_ms + kInputHoldAfterSwitchMs;
      } else if (switched(output_, output)) {
        shown = device_content(false, output.label, output.muted, output.headphones);
        hold_input_until_ms_ = now_ms + kInputHoldAfterSwitchMs;
      } else if (output.present && moved(*output_, output)) {
        shown = volume_content(false, output.level, output.muted, output.headphones);
        hold_input_until_ms_ = now_ms + kInputHoldAfterOutputMs;
      }
    }
    if (!shown && input_ && now_ms >= hold_input_until_ms_) {
      if (switched(input_, input)) {
        shown = device_content(true, input.label, input.muted);
      } else if (input.present && input_->present && moved(*input_, input)) {
        shown = volume_content(true, input.level, input.muted);
      }
    }
    output_ = output;
    input_ = input;
    if (settling) {
      return std::nullopt;
    }
    return shown;
  }

  std::optional<Content> AudioTracker::preview(bool input, const Device& device, std::int64_t now_ms) {
    if (!connected_ || now_ms < settle_until_ms_ || !device.present) {
      return std::nullopt;
    }
    if (input) {
      input_ = device;
    } else {
      output_ = device;
      hold_input_until_ms_ = now_ms + kInputHoldAfterOutputMs;
    }
    return volume_content(input, device.level, device.muted, device.headphones);
  }

  // ---- Brightness ---------------------------------------------------------------------------------

  std::optional<Content> BrightnessTracker::update(const std::map<std::string, double>& levels) {
    std::optional<Content> shown;
    std::map<std::string, int> next;
    for (const auto& [output, level] : levels) {
      const int percent = static_cast<int>(std::lround(std::clamp(level, 0.0, 1.0) * 100.0));
      const auto known = percents_.find(output);
      if (known != percents_.end() && known->second != percent) {
        shown = brightness_content(level);
      }
      next.emplace(output, percent);
    }
    percents_ = std::move(next);
    return shown;
  }

  // ---- Lock keys ----------------------------------------------------------------------------------

  std::optional<Content> LockKeysTracker::update(const LockState& state) {
    if (!last_) {
      last_ = state;
      return std::nullopt;
    }
    std::optional<Content> shown;
    if (state.caps != last_->caps) {
      shown = lock_key_content(LockKey::Caps, state.caps);
    } else if (state.num != last_->num) {
      shown = lock_key_content(LockKey::Num, state.num);
    } else if (state.scroll != last_->scroll) {
      shown = lock_key_content(LockKey::Scroll, state.scroll);
    }
    last_ = state;
    return shown;
  }

} // namespace shelly::osd
