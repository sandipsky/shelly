// SND-10 to SND-16 (TEST-01): the event sounds from plain values: where a setting's file
// is, reading WAV files, and which notifications and USB devices are heard.
#include "core/sound.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace sound = shelly::sound;
namespace notifications = shelly::notifications;
using sound::Format;
using sound::UsbGate;

namespace {

  using Bytes = std::vector<std::uint8_t>;

  void put16(Bytes& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
  }

  void put32(Bytes& out, std::uint32_t value) {
    put16(out, static_cast<std::uint16_t>(value & 0xFFFF));
    put16(out, static_cast<std::uint16_t>(value >> 16));
  }

  void put(Bytes& out, std::string_view text) { out.insert(out.end(), text.begin(), text.end()); }

  struct Spec {
    std::uint16_t tag = 1;
    std::uint16_t channels = 2;
    std::uint32_t rate = 48000;
    std::uint16_t bits = 16;
    bool extensible = false;
    std::uint16_t block = 0; // 0: channels * bits / 8.
  };

  // A WAV file with `frames` of silence-like bytes, as a recorder would write it.
  Bytes wav(const Spec& spec, std::uint32_t frames, std::string_view before_data = {}) {
    const std::uint16_t block =
        spec.block != 0 ? spec.block : static_cast<std::uint16_t>(spec.channels * spec.bits / 8);
    Bytes fmt;
    put16(fmt, spec.extensible ? std::uint16_t{0xFFFE} : spec.tag);
    put16(fmt, spec.channels);
    put32(fmt, spec.rate);
    put32(fmt, spec.rate * block);
    put16(fmt, block);
    put16(fmt, spec.bits);
    if (spec.extensible) {
      put16(fmt, 22);        // cbSize
      put16(fmt, spec.bits); // Valid bits.
      put32(fmt, 3);         // Channel mask.
      put16(fmt, spec.tag);  // The sub-format GUID starts with the real format.
      for (int i = 0; i < 14; ++i) {
        fmt.push_back(0);
      }
    }

    Bytes out;
    put(out, "RIFF");
    put32(out, 0);
    put(out, "WAVE");
    put(out, "fmt ");
    put32(out, static_cast<std::uint32_t>(fmt.size()));
    out.insert(out.end(), fmt.begin(), fmt.end());
    put(out, before_data);
    put(out, "data");
    put32(out, frames * block);
    for (std::uint32_t i = 0; i < frames * block; ++i) {
      out.push_back(static_cast<std::uint8_t>(i));
    }
    return out;
  }

  notifications::Notification notification() {
    notifications::Notification n;
    n.id = 1;
    n.summary = "Message";
    return n;
  }

  sound::UsbDevice stick(const std::string& port = "1-2") {
    return {"/sys/devices/pci0000:00/0000:00:14.0/usb1/" + port, port, "removable"};
  }

} // namespace

TEST_CASE("Each event has its setting", "[sound]") {
  // SND-01 to SND-05
  CHECK(sound::key(sound::Event::Startup) == "sounds.startup");
  CHECK(sound::key(sound::Event::Shutdown) == "sounds.shutdown");
  CHECK(sound::key(sound::Event::UsbInsert) == "sounds.usb_insert");
  CHECK(sound::key(sound::Event::UsbRemove) == "sounds.usb_remove");
  CHECK(sound::key(sound::Event::Notification) == "sounds.notification");
  CHECK(sound::kEvents.size() == 5);
}

TEST_CASE("A setting names one of Shelly's sounds, a file, or nothing", "[sound]") {
  // SND-10
  const std::filesystem::path data = "/usr/share/shelly";
  const std::filesystem::path home = "/home/ada";

  CHECK_FALSE(sound::resolve("", data, home).has_value());
  CHECK(sound::resolve("notification.wav", data, home) == data / "sounds" / "notification.wav");
  CHECK(sound::resolve("/opt/sounds/ding.wav", data, home) == std::filesystem::path{"/opt/sounds/ding.wav"});
  CHECK(sound::resolve("~/Music/ding.wav", data, home) == home / "Music" / "ding.wav");
  // A name is a name: nothing climbs out of the sounds folder.
  CHECK_FALSE(sound::resolve("..", data, home).has_value());
  CHECK_FALSE(sound::resolve(".", data, home).has_value());

  SECTION("a chosen file is stored the short way") {
    CHECK(sound::value_for(data / "sounds" / "usb_insert.wav", data, home) == "usb_insert.wav");
    CHECK(sound::value_for(home / "Music" / "ding.wav", data, home) == "~/Music/ding.wav");
    CHECK(sound::value_for("/opt/sounds/ding.wav", data, home) == "/opt/sounds/ding.wav");
    // Another user's folder that merely starts the same is not home.
    CHECK(sound::value_for("/home/adam/ding.wav", data, home) == "/home/adam/ding.wav");

    for (const char* value : {"usb_insert.wav", "~/Music/ding.wav", "/opt/sounds/ding.wav"}) {
      CHECK(sound::value_for(*sound::resolve(value, data, home), data, home) == value);
    }
  }
}

TEST_CASE("The startup marker is one file for each login session", "[sound]") {
  // SND-13
  CHECK(sound::startup_marker("/run/user/1000", "3") == std::filesystem::path{"/run/user/1000/shelly-started-3"});
  CHECK(sound::startup_marker("/run/user/1000", "c2") == std::filesystem::path{"/run/user/1000/shelly-started-c2"});
  CHECK(sound::startup_marker("/run/user/1000", "") == std::filesystem::path{"/run/user/1000/shelly-started"});
  // An id that is no plain word names no path of its own.
  CHECK(sound::startup_marker("/run/user/1000", "../x") == std::filesystem::path{"/run/user/1000/shelly-started"});
  CHECK(sound::startup_marker({}, "3").empty());
}

TEST_CASE("WAV files are read as they are", "[sound]") {
  // SND-11: the owner's files are 16-bit stereo at 48 kHz.
  const sound::Loaded loaded = sound::parse_wave(wav({}, 480));
  REQUIRE(loaded.wave.has_value());
  CHECK(loaded.error.empty());
  CHECK(loaded.wave->format == Format::S16);
  CHECK(loaded.wave->channels == 2);
  CHECK(loaded.wave->rate == 48000);
  CHECK(loaded.wave->frame_bytes() == 4);
  CHECK(loaded.wave->frames() == 480);
  CHECK(loaded.wave->duration_ms() == 10);
  // The samples themselves, untouched.
  CHECK(loaded.wave->data[0] == 0);
  CHECK(loaded.wave->data[5] == 5);

  SECTION("every sample format PipeWire takes") {
    struct Case {
      std::uint16_t tag;
      std::uint16_t bits;
      Format format;
    };
    for (const Case& entry :
         {Case{1, 8, Format::U8}, Case{1, 16, Format::S16}, Case{1, 24, Format::S24}, Case{1, 32, Format::S32},
          Case{3, 32, Format::F32}, Case{3, 64, Format::F64}}) {
      INFO(entry.tag << " " << entry.bits);
      const sound::Loaded read = sound::parse_wave(wav({.tag = entry.tag, .channels = 1, .bits = entry.bits}, 10));
      REQUIRE(read.wave.has_value());
      CHECK(read.wave->format == entry.format);
      CHECK(read.wave->frames() == 10);
      CHECK(read.wave->frame_bytes() == entry.bits / 8U);
    }
  }

  SECTION("the extensible header names the format in its GUID") {
    const sound::Loaded pcm = sound::parse_wave(wav({.tag = 1, .channels = 6, .bits = 24, .extensible = true}, 4));
    REQUIRE(pcm.wave.has_value());
    CHECK(pcm.wave->format == Format::S24);
    CHECK(pcm.wave->channels == 6);
    const sound::Loaded floating = sound::parse_wave(wav({.tag = 3, .bits = 32, .extensible = true}, 4));
    REQUIRE(floating.wave.has_value());
    CHECK(floating.wave->format == Format::F32);
  }

  SECTION("other chunks are stepped over, odd sizes padded") {
    Bytes list;
    put(list, "LIST");
    put32(list, 5);
    put(list, "INFOx");
    list.push_back(0); // The pad byte.
    const sound::Loaded read =
        sound::parse_wave(wav({}, 3, std::string_view{reinterpret_cast<const char*>(list.data()), list.size()}));
    REQUIRE(read.wave.has_value());
    CHECK(read.wave->frames() == 3);
  }

  SECTION("a file cut short plays as far as it goes, in whole frames") {
    Bytes cut = wav({}, 100);
    cut.resize(cut.size() - 4 * 40 - 3); // Forty frames and a bit are missing.
    const sound::Loaded read = sound::parse_wave(cut);
    REQUIRE(read.wave.has_value());
    CHECK(read.wave->frames() == 59);
  }
}

TEST_CASE("What is not a playable WAV file is refused, with the reason", "[sound]") {
  // SND-11
  CHECK(sound::parse_wave(Bytes{}).error == "not a WAV file");
  Bytes ogg;
  put(ogg, "OggS and some more bytes");
  CHECK(sound::parse_wave(ogg).error == "not a WAV file");

  CHECK(
      sound::parse_wave(wav({.tag = 85}, 10)).error
      == "a compressed WAV file (format 85); only PCM and float are played"
  );
  CHECK(sound::parse_wave(wav({.channels = 12}, 10)).error == "a WAV file with 12 channels; 1 to 8 are played");
  CHECK(
      sound::parse_wave(wav({.channels = 0, .block = 2}, 10)).error == "a WAV file with 0 channels; 1 to 8 are played"
  );
  CHECK(sound::parse_wave(wav({.bits = 12}, 10)).error == "a WAV file with 12-bit samples that Shelly does not play");
  // 24 bits kept in 32 are not the bytes the format says.
  CHECK(
      sound::parse_wave(wav({.bits = 24, .block = 8}, 10)).error
      == "a WAV file with 24-bit samples that Shelly does not play"
  );
  CHECK(sound::parse_wave(wav({.rate = 0}, 10)).error == "a WAV file with a broken header");
  CHECK(sound::parse_wave(wav({}, 0)).error == "a WAV file without audio");

  Bytes headless = wav({}, 10);
  headless[12] = 'x'; // No "fmt " chunk any more.
  CHECK(sound::parse_wave(headless).error == "a WAV file without a format");

  Bytes no_data = wav({}, 10);
  no_data.resize(36); // Ends after the format.
  CHECK(sound::parse_wave(no_data).error == "a WAV file without audio");

  for (const Bytes& broken : {Bytes{'R', 'I', 'F', 'F'}, Bytes(11, 0), Bytes(64, 0xFF)}) {
    CHECK_FALSE(sound::parse_wave(broken).wave.has_value());
  }
}

TEST_CASE("Files are loaded whole, up to a size", "[sound]") {
  const std::filesystem::path folder = std::filesystem::temp_directory_path() / "shelly-test-sound";
  std::filesystem::create_directories(folder);
  const std::filesystem::path file = folder / "ding.wav";
  {
    const Bytes bytes = wav({.channels = 1}, 24000);
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  }
  const sound::Loaded loaded = sound::load(file);
  REQUIRE(loaded.wave.has_value());
  CHECK(loaded.wave->duration_ms() == 500);

  CHECK(sound::load(folder / "missing.wav").error == "the file cannot be read");
  CHECK(sound::load(folder).wave.has_value() == false);

  // SND-11: a sparse file past the limit is refused by its size alone.
  const std::filesystem::path huge = folder / "huge.wav";
  {
    std::ofstream out(huge, std::ios::binary);
  }
  std::filesystem::resize_file(huge, sound::kMaxFileBytes + 1);
  CHECK(sound::load(huge).error == "larger than 16 MiB");
  std::filesystem::remove_all(folder);
}

TEST_CASE("A notification is heard when its toast appears", "[sound]") {
  // SND-16
  using notifications::Event;
  const notifications::Notification n = notification();
  CHECK(sound::heard(n, Event::Added, false, false));

  CHECK_FALSE(sound::heard(n, Event::Updated, false, false));
  CHECK_FALSE(sound::heard(n, Event::Closed, false, false));
  // LOCK-24: no toast while locked.
  CHECK_FALSE(sound::heard(n, Event::Added, false, true));

  SECTION("Do Not Disturb silences all but what bypasses it") {
    CHECK_FALSE(sound::heard(n, Event::Added, true, false));
    notifications::Notification urgent = notification();
    urgent.dnd = notifications::DndPolicy::Bypass;
    CHECK(sound::heard(urgent, Event::Added, true, false));
    CHECK_FALSE(sound::heard(urgent, Event::Added, true, true));
  }

  SECTION("the sender's suppress-sound hint") {
    notifications::Notification silent = notification();
    silent.suppress_sound = true;
    CHECK_FALSE(sound::heard(silent, Event::Added, false, false));
  }
}

TEST_CASE("The suppress-sound hint travels with the notification", "[sound]") {
  std::int64_t now = 1000;
  notifications::Manager manager({[&now] { return now; }, [&now] { return now; }});
  notifications::Request request;
  request.summary = "Call";
  request.suppress_sound = true;
  const std::uint32_t id = manager.add(request);
  REQUIRE(manager.find(id) != nullptr);
  CHECK(manager.find(id)->suppress_sound);

  // A replacement brings its own hint.
  notifications::Request louder;
  louder.replaces_id = id;
  louder.summary = "Call ended";
  CHECK(manager.add(louder) == id);
  CHECK_FALSE(manager.find(id)->suppress_sound);
}

TEST_CASE("Which USB devices count", "[sound]") {
  // SND-15
  CHECK(sound::counts(stick()));
  CHECK(sound::counts({"/sys/devices/usb1/1-2/1-2.4", "1-2.4", "unknown"}));
  CHECK(sound::counts({"/sys/devices/usb1/1-3", "1-3", ""}));
  // Root hubs come and go with their controller, not with a plug.
  CHECK_FALSE(sound::counts({"/sys/devices/pci0000:00/0000:00:14.0/usb1", "usb1", "unknown"}));
  // A built-in webcam or Bluetooth adapter.
  CHECK_FALSE(sound::counts({"/sys/devices/usb1/1-7", "1-7", "fixed"}));
  CHECK_FALSE(sound::counts({}));
}

TEST_CASE("Plugging a USB device in and out is heard once each", "[sound]") {
  // SND-15
  using Heard = UsbGate::Heard;
  UsbGate gate;
  CHECK(gate.added(stick(), 10'000) == Heard::Inserted);
  // udev says it again (another action, a rescan): nothing new.
  CHECK(gate.added(stick(), 10'050) == Heard::Nothing);
  CHECK(gate.removed(stick().syspath, 20'000) == Heard::Removed);
  CHECK(gate.removed(stick().syspath, 20'010) == Heard::Nothing);
  // In again, and straight out: both are heard, they are different sounds.
  CHECK(gate.added(stick(), 30'000) == Heard::Inserted);
  CHECK(gate.removed(stick().syspath, 30'200) == Heard::Removed);

  SECTION("a device that was there at the start is silent until it goes") {
    UsbGate fresh;
    fresh.present(stick("1-4"));
    CHECK(fresh.added(stick("1-4"), 1'000) == Heard::Nothing);
    CHECK(fresh.removed(stick("1-4").syspath, 2'000) == Heard::Removed);
  }

  SECTION("what does not count is silent both ways") {
    const sound::UsbDevice webcam{"/sys/devices/usb1/1-7", "1-7", "fixed"};
    CHECK(gate.added(webcam, 40'000) == Heard::Nothing);
    CHECK(gate.removed(webcam.syspath, 41'000) == Heard::Nothing);
    CHECK(gate.removed("/sys/devices/usb1/never-seen", 42'000) == Heard::Nothing);
  }
}

TEST_CASE("A hub's devices arriving together are one sound", "[sound]") {
  // SND-15
  using Heard = UsbGate::Heard;
  UsbGate gate;
  CHECK(gate.added(stick("1-2"), 5'000) == Heard::Inserted);
  CHECK(gate.added(stick("1-2.1"), 5'400) == Heard::Nothing);
  CHECK(gate.added(stick("1-2.2"), 6'200) == Heard::Nothing); // Less than a second after the last.
  CHECK(gate.added(stick("1-2.3"), 7'100) == Heard::Nothing);
  // A device plugged in later is its own event.
  CHECK(gate.added(stick("1-3"), 9'000) == Heard::Inserted);

  // The hub pulled out takes everything with it: one sound.
  CHECK(gate.removed(stick("1-2.3").syspath, 20'000) == Heard::Removed);
  CHECK(gate.removed(stick("1-2.2").syspath, 20'010) == Heard::Nothing);
  CHECK(gate.removed(stick("1-2.1").syspath, 20'020) == Heard::Nothing);
  CHECK(gate.removed(stick("1-2").syspath, 20'030) == Heard::Nothing);
  CHECK(gate.removed(stick("1-3").syspath, 30'000) == Heard::Removed);
}

TEST_CASE("USB devices are silent around sleep and at shutdown", "[sound]") {
  // SND-15: devices that drop off and come back with the machine are not plugs.
  using Heard = UsbGate::Heard;
  UsbGate gate;
  gate.present(stick("1-2"));

  gate.sleeping(true, 10'000);
  CHECK(gate.removed(stick("1-2").syspath, 10'100) == Heard::Nothing);
  gate.sleeping(false, 60'000);
  CHECK(gate.added(stick("1-2"), 61'000) == Heard::Nothing);
  CHECK(gate.added(stick("1-5"), 64'999) == Heard::Nothing);
  // Five seconds after waking, plugs are plugs again; what came back is known.
  CHECK(gate.removed(stick("1-2").syspath, 66'000) == Heard::Removed);
  CHECK(gate.added(stick("1-6"), 70'000) == Heard::Inserted);

  gate.silence();
  CHECK(gate.removed(stick("1-6").syspath, 80'000) == Heard::Nothing);
  CHECK(gate.added(stick("1-8"), 90'000) == Heard::Nothing);
}
