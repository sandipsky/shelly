#pragma once

#include "core/notifications.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The pure part of the event sounds (§6.11, SND-01 to SND-17): which events there are and
// their settings, where a setting's file is, reading a WAV file, and the rules that decide
// whether a notification or a USB device is heard. Unit-tested from plain values; the
// player and the udev watcher are in services/.
namespace shelly::sound {

  // SND-01 to SND-05.
  enum class Event { Startup, Shutdown, UsbInsert, UsbRemove, Notification };

  inline constexpr std::array<Event, 5> kEvents = {
      Event::Startup, Event::Shutdown, Event::UsbInsert, Event::UsbRemove, Event::Notification
  };

  // The event's setting: "sounds.startup", ...
  [[nodiscard]] std::string_view key(Event event);

  // SND-10: where a setting's sound is. An empty value is no sound; a bare file name is
  // one of Shelly's own sounds in `<data_dir>/sounds`; anything else is a path, where a
  // leading "~" is `home`. Nothing for an empty value, and for a name that is no file name
  // ("..").
  [[nodiscard]] std::optional<std::filesystem::path>
  resolve(std::string_view value, const std::filesystem::path& data_dir, const std::filesystem::path& home);

  // The value to store for a chosen file: its bare name when it is one of Shelly's own
  // sounds, otherwise the path, with `home` written as "~".
  [[nodiscard]] std::string value_for(
      const std::filesystem::path& file, const std::filesystem::path& data_dir, const std::filesystem::path& home
  );

  // SND-13: the file that says Shelly has started before in this login session, so the
  // startup sound is not played again when the shell is restarted. It lives in the
  // runtime directory, which goes with the user's last session. Empty without a runtime
  // directory: then a first start cannot be told from a restart.
  [[nodiscard]] std::filesystem::path
  startup_marker(const std::filesystem::path& runtime_dir, std::string_view session_id);

  // ---- WAV ---------------------------------------------------------------------------------------

  // Sample formats PipeWire takes as they are; all little-endian, as WAV stores them.
  enum class Format { U8, S16, S24, S32, F32, F64 };

  [[nodiscard]] std::size_t bytes_per_sample(Format format);

  // SND-11: larger files are refused; an event sound is seconds long.
  inline constexpr std::size_t kMaxFileBytes = std::size_t{16} * 1024 * 1024;
  inline constexpr int kMaxChannels = 8;

  // A WAV file's audio, ready to hand to the output as it is.
  struct Wave {
    Format format = Format::S16;
    int channels = 0;
    int rate = 0;                   // Frames per second.
    std::vector<std::uint8_t> data; // Whole frames, interleaved.

    [[nodiscard]] std::size_t frame_bytes() const {
      return bytes_per_sample(format) * static_cast<std::size_t>(channels);
    }
    [[nodiscard]] std::size_t frames() const { return frame_bytes() == 0 ? 0 : data.size() / frame_bytes(); }
    [[nodiscard]] std::int64_t duration_ms() const;
  };

  struct Loaded {
    std::optional<Wave> wave;
    std::string error; // Why not, for the log and for Settings; empty when `wave` is set.
  };

  // Reads RIFF/WAVE bytes: PCM of 8, 16, 24 or 32 bits and IEEE float of 32 or 64 bits,
  // plain or WAVE_FORMAT_EXTENSIBLE, 1 to 8 channels. A data chunk cut short by the end
  // of the file is played as far as it goes.
  [[nodiscard]] Loaded parse_wave(std::span<const std::uint8_t> bytes);

  // Reads and parses a file. Blocking: for a worker thread (NFR-01).
  [[nodiscard]] Loaded load(const std::filesystem::path& file);

  // ---- Notifications -----------------------------------------------------------------------------

  // SND-16: whether a notification event is heard: a new notification's toast appearing,
  // which it does not in Do Not Disturb (unless it bypasses) or while the session is locked
  // (LOCK-24); not an update, and not when the sender asked for silence.
  [[nodiscard]] bool
  heard(const notifications::Notification& notification, notifications::Event event, bool dnd, bool locked);

  // ---- USB ---------------------------------------------------------------------------------------

  // Monotonic milliseconds.
  using Ms = std::int64_t;

  // SND-15: several devices arriving together make one sound.
  inline constexpr Ms kUsbRepeatMs = 1000;
  // Devices that come back after sleep are not heard.
  inline constexpr Ms kUsbQuietAfterWakeMs = 5000;

  // A USB device as udev names it.
  struct UsbDevice {
    std::string syspath;   // "/sys/devices/.../usb1/1-2"
    std::string sysname;   // "1-2"; a root hub is "usb1".
    std::string removable; // The kernel's attribute: "removable", "fixed", "unknown" or empty.
  };

  // Whether plugging this device in and out is heard at all: not a root hub, and not a
  // device the kernel calls fixed (a built-in webcam, a Bluetooth adapter switched on).
  [[nodiscard]] bool counts(const UsbDevice& device);

  // Decides which udev events of USB devices are heard (SND-15).
  class UsbGate {
  public:
    enum class Heard { Nothing, Inserted, Removed };

    // A device that was there when Shelly started: silent, but its removal is heard.
    void present(const UsbDevice& device);
    Heard added(const UsbDevice& device, Ms now);
    // Only the path is known of a device that is gone.
    Heard removed(const std::string& syspath, Ms now);

    // The machine goes to sleep, or is back.
    void sleeping(bool asleep, Ms now);
    // Nothing is heard while the machine is shutting down.
    void silence(bool silent = true) { silent_ = silent; }

  private:
    [[nodiscard]] bool quiet(Ms now) const;

    std::set<std::string> known_; // Devices whose removal is heard.
    std::optional<Ms> last_inserted_;
    std::optional<Ms> last_removed_;
    bool asleep_ = false;
    std::optional<Ms> quiet_until_;
    bool silent_ = false;
  };

} // namespace shelly::sound
