// OSD-02, OSD-04, TEST-01: what the OSD shows and when (docs/parity/osd.md).
#include "core/osd.hpp"
#include "services/lock_keys_service.hpp"
#include "support.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace shelly::osd;
namespace glyphs = shelly::glyphs;

namespace {

  AudioTracker::Device device(std::uint32_t id, double level, bool muted = false, std::string label = "Speakers") {
    return AudioTracker::Device{true, id, std::move(label), level, muted};
  }

} // namespace

TEST_CASE("volume content follows the reference's glyph and colour rules", "[osd]") {
  const Content half = volume_content(false, 0.45, false);
  CHECK(half.text == "45 %");
  CHECK(half.level == 0.45);
  CHECK(half.glyph == glyphs::glyph("volume"));
  CHECK(volume_content(false, 0.2, false).glyph == glyphs::glyph("volume-2"));
  CHECK(volume_content(false, 0.0, false).glyph == glyphs::glyph("volume-off"));
  const Content muted = volume_content(false, 0.5, true);
  CHECK(muted.inactive);
  CHECK(muted.glyph == glyphs::glyph("volume-off"));
  const Content loud = volume_content(false, 1.25, false);
  CHECK(loud.over_limit);
  CHECK(loud.level == 1.0);
  CHECK(loud.text == "125 %");
  CHECK(volume_content(true, 0.3, true).glyph == glyphs::glyph("microphone-off"));
  // AUD-05: on headphones the output's glyph is a headset; the input keeps its microphone.
  CHECK(volume_content(false, 0.45, false, true).glyph == glyphs::glyph("headset"));
  CHECK(volume_content(false, 0.45, true, true).glyph == glyphs::glyph("headset-off"));
  CHECK(volume_content(true, 0.45, false, true).glyph == glyphs::glyph("microphone"));
  CHECK(device_content(false, "RYTE T1", false, true).glyph == glyphs::glyph("headset"));
}

TEST_CASE("the text kinds", "[osd]") {
  CHECK(bluetooth_content(false).text == "Bluetooth Off");
  CHECK(bluetooth_content(false).inactive);
  CHECK(power_profile_content("power-saver").glyph == glyphs::glyph("leaf"));
  CHECK(power_profile_content("custom").text == "custom");
  CHECK(dnd_content(true).glyph == glyphs::glyph("bell-off"));
  CHECK_FALSE(dnd_content(true).inactive);
  CHECK(lock_key_content(LockKey::Num, true).text == "Num Lock On");
  CHECK(brightness_content(0.2).glyph == glyphs::glyph("brightness-down"));
  CHECK_FALSE(brightness_content(0.8).level == std::nullopt);
}

TEST_CASE("audio changes show after the first two seconds", "[osd][audio]") {
  AudioTracker tracker;
  std::int64_t now = 10'000;
  const AudioTracker::Device mic{true, 50, "Mic", 0.5, false};
  CHECK_FALSE(tracker.update(device(40, 0.5), mic, now).has_value()); // Not connected yet.
  tracker.set_connected(true, now);
  CHECK_FALSE(tracker.update(device(40, 0.5), mic, now).has_value());
  now += 1000;
  CHECK_FALSE(tracker.update(device(40, 0.6), mic, now).has_value()); // Settling.
  now += 1500;

  SECTION("a level change shows; a tiny one does not") {
    CHECK_FALSE(tracker.update(device(40, 0.602), mic, now).has_value());
    const std::optional<Content> shown = tracker.update(device(40, 0.7), mic, now);
    REQUIRE(shown.has_value());
    CHECK(shown->kind == Kind::VolumeOutput);
    CHECK(shown->text == "70 %");
  }

  SECTION("a mute change shows") {
    const std::optional<Content> shown = tracker.update(device(40, 0.6, true), mic, now);
    REQUIRE(shown.has_value());
    CHECK(shown->inactive);
  }

  SECTION("a new default device shows its name") {
    const std::optional<Content> shown = tracker.update(device(41, 0.6, false, "Headphones"), mic, now);
    REQUIRE(shown.has_value());
    CHECK(shown->text == "Headphones");
    CHECK_FALSE(shown->level.has_value());
  }

  SECTION("input waits briefly after an output OSD") {
    REQUIRE(tracker.update(device(40, 0.7), mic, now).has_value());
    AudioTracker::Device louder_mic = mic;
    louder_mic.level = 0.9;
    CHECK_FALSE(tracker.update(device(40, 0.7), louder_mic, now + 100).has_value());
    louder_mic.level = 0.3;
    const std::optional<Content> shown = tracker.update(device(40, 0.7), louder_mic, now + 600);
    REQUIRE(shown.has_value());
    CHECK(shown->kind == Kind::VolumeInput);
  }

  SECTION("a device that goes away shows nothing") {
    CHECK_FALSE(tracker.update(AudioTracker::Device{}, mic, now).has_value());
  }

  SECTION("headphones change the glyph, and plugging them in shows nothing") {
    AudioTracker::Device jack = device(40, 0.6);
    jack.headphones = true;
    CHECK_FALSE(tracker.update(jack, mic, now).has_value()); // Same sink, its route switched.
    jack.level = 0.7;
    const std::optional<Content> shown = tracker.update(jack, mic, now);
    REQUIRE(shown.has_value());
    CHECK(shown->glyph == glyphs::glyph("headset"));
  }

  SECTION("a preview shows at once and its echo shows nothing") {
    REQUIRE(tracker.preview(false, device(40, 0.8), now).has_value());
    CHECK_FALSE(tracker.update(device(40, 0.8), mic, now + 30).has_value());
  }
}

TEST_CASE("brightness shows whole-percent changes of a known output", "[osd]") {
  BrightnessTracker tracker;
  CHECK_FALSE(tracker.update({{"eDP-1", 0.5}}).has_value());
  CHECK_FALSE(tracker.update({{"eDP-1", 0.502}}).has_value());
  const std::optional<Content> shown = tracker.update({{"eDP-1", 0.6}});
  REQUIRE(shown.has_value());
  CHECK(shown->text == "60 %");
  CHECK_FALSE(tracker.update({{"eDP-1", 0.6}, {"DP-2", 0.3}}).has_value()); // A new output is a baseline.
}

TEST_CASE("on/off states show changes after a baseline", "[osd]") {
  ChangeTracker<bool> powered;
  CHECK_FALSE(powered.update(true));
  CHECK_FALSE(powered.update(true));
  CHECK(powered.update(false));

  LockKeysTracker locks;
  CHECK_FALSE(locks.update(LockState{false, true, false}).has_value());
  const std::optional<Content> both = locks.update(LockState{true, false, false});
  REQUIRE(both.has_value());
  CHECK(both->text == "Caps Lock On"); // Caps before Num.
  const std::optional<Content> num = locks.update(LockState{true, true, false});
  REQUIRE(num.has_value());
  CHECK(num->text == "Num Lock On");
}

TEST_CASE("lock keys come from the keyboard LEDs in sysfs", "[osd]") {
  shelly::test::TempDir root;
  const auto leds = root.path() / "class" / "leds";
  std::filesystem::create_directories(leds / "input3::capslock");
  std::filesystem::create_directories(leds / "input3::numlock");
  std::filesystem::create_directories(leds / "input7::numlock");
  std::filesystem::create_directories(leds / "platform::kbd_backlight");
  shelly::test::write_file(leds / "input3::capslock" / "brightness", "1");
  shelly::test::write_file(leds / "input3::numlock" / "brightness", "0");
  shelly::test::write_file(leds / "input7::numlock" / "brightness", "1");
  const std::optional<LockState> state = shelly::services::LockKeysService::read(root.path());
  REQUIRE(state.has_value());
  CHECK(state->caps);
  CHECK(state->num); // Any lit LED of a key counts.
  CHECK_FALSE(state->scroll);
  CHECK_FALSE(shelly::services::LockKeysService::read(root.path() / "none").has_value());
}
