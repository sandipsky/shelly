#include "core/sound.hpp"

#include "core/wallpaper.hpp"

#include <algorithm>
#include <format>
#include <fstream>
#include <system_error>

namespace shelly::sound {

  namespace {

    constexpr std::uint16_t kTagPcm = 1;
    constexpr std::uint16_t kTagFloat = 3;
    constexpr std::uint16_t kTagExtensible = 0xFFFE;

    // A rate no file of an event sound has; beyond it the header is taken to be broken.
    constexpr std::uint32_t kMaxRate = 768000;

    std::uint16_t u16(std::span<const std::uint8_t> bytes, std::size_t at) {
      return static_cast<std::uint16_t>(bytes[at] | (bytes[at + 1] << 8));
    }

    std::uint32_t u32(std::span<const std::uint8_t> bytes, std::size_t at) {
      return static_cast<std::uint32_t>(bytes[at])
          | (static_cast<std::uint32_t>(bytes[at + 1]) << 8)
          | (static_cast<std::uint32_t>(bytes[at + 2]) << 16)
          | (static_cast<std::uint32_t>(bytes[at + 3]) << 24);
    }

    bool tag_is(std::span<const std::uint8_t> bytes, std::size_t at, std::string_view tag) {
      return std::equal(tag.begin(), tag.end(), bytes.begin() + static_cast<std::ptrdiff_t>(at));
    }

    Loaded failed(std::string error) { return Loaded{std::nullopt, std::move(error)}; }

    std::optional<Format> format_of(std::uint16_t tag, std::uint16_t bits) {
      if (tag == kTagPcm) {
        switch (bits) {
        case 8:
          return Format::U8;
        case 16:
          return Format::S16;
        case 24:
          return Format::S24;
        case 32:
          return Format::S32;
        default:
          return std::nullopt;
        }
      }
      if (tag == kTagFloat) {
        if (bits == 32) {
          return Format::F32;
        }
        if (bits == 64) {
          return Format::F64;
        }
      }
      return std::nullopt;
    }

  } // namespace

  std::string_view key(Event event) {
    switch (event) {
    case Event::Startup:
      return "sounds.startup";
    case Event::Shutdown:
      return "sounds.shutdown";
    case Event::UsbInsert:
      return "sounds.usb_insert";
    case Event::UsbRemove:
      return "sounds.usb_remove";
    case Event::Notification:
      return "sounds.notification";
    }
    return "";
  }

  std::optional<std::filesystem::path>
  resolve(std::string_view value, const std::filesystem::path& data_dir, const std::filesystem::path& home) {
    if (value.empty()) {
      return std::nullopt;
    }
    if (value.find('/') == std::string_view::npos && value != "~") {
      if (value == "." || value == "..") {
        return std::nullopt;
      }
      return data_dir / "sounds" / std::string{value};
    }
    return wallpaper::expand_home(value, home);
  }

  std::string value_for(
      const std::filesystem::path& file, const std::filesystem::path& data_dir, const std::filesystem::path& home
  ) {
    if (file.has_filename() && file.parent_path() == data_dir / "sounds") {
      return file.filename().string();
    }
    if (!home.empty()) {
      const std::string prefix = home.string() + "/";
      const std::string text = file.string();
      if (text.starts_with(prefix)) {
        return "~/" + text.substr(prefix.size());
      }
    }
    return file.string();
  }

  std::filesystem::path startup_marker(const std::filesystem::path& runtime_dir, std::string_view session_id) {
    if (runtime_dir.empty()) {
      return {};
    }
    // logind's ids are short words ("2", "c1"); anything else is kept out of the name.
    std::string name = "shelly-started";
    const bool plain = !session_id.empty() && std::ranges::all_of(session_id, [](char c) {
      return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_';
    });
    if (plain) {
      name += "-";
      name += session_id;
    }
    return runtime_dir / name;
  }

  std::size_t bytes_per_sample(Format format) {
    switch (format) {
    case Format::U8:
      return 1;
    case Format::S16:
      return 2;
    case Format::S24:
      return 3;
    case Format::S32:
    case Format::F32:
      return 4;
    case Format::F64:
      return 8;
    }
    return 0;
  }

  std::int64_t Wave::duration_ms() const { return rate <= 0 ? 0 : static_cast<std::int64_t>(frames()) * 1000 / rate; }

  Loaded parse_wave(std::span<const std::uint8_t> bytes) {
    if (bytes.size() < 12 || !tag_is(bytes, 0, "RIFF") || !tag_is(bytes, 8, "WAVE")) {
      return failed("not a WAV file");
    }

    std::optional<Wave> wave;
    std::optional<std::pair<std::size_t, std::size_t>> data; // Offset and size.
    std::size_t at = 12;
    while (at + 8 <= bytes.size()) {
      const std::size_t size = u32(bytes, at + 4);
      const std::size_t body = at + 8;
      const std::size_t left = bytes.size() - body;

      if (tag_is(bytes, at, "fmt ")) {
        if (size < 16 || left < 16) {
          return failed("a WAV file with a broken header");
        }
        std::uint16_t tag = u16(bytes, body);
        const std::uint16_t channels = u16(bytes, body + 2);
        const std::uint32_t rate = u32(bytes, body + 4);
        const std::uint16_t block = u16(bytes, body + 12);
        const std::uint16_t bits = u16(bytes, body + 14);
        if (tag == kTagExtensible) {
          // The real format is the start of the sub-format GUID.
          if (size < 40 || left < 40) {
            return failed("a WAV file with a broken header");
          }
          tag = u16(bytes, body + 24);
        }
        if (tag != kTagPcm && tag != kTagFloat) {
          return failed(std::format("a compressed WAV file (format {}); only PCM and float are played", tag));
        }
        if (channels < 1 || channels > kMaxChannels) {
          return failed(std::format("a WAV file with {} channels; 1 to {} are played", channels, kMaxChannels));
        }
        if (rate == 0 || rate > kMaxRate) {
          return failed("a WAV file with a broken header");
        }
        const std::optional<Format> format = format_of(tag, bits);
        // The samples must fill their bytes: no 24 bits in 32, no 12 in 16.
        if (!format || block != bytes_per_sample(*format) * channels) {
          return failed(std::format("a WAV file with {}-bit samples that Shelly does not play", bits));
        }
        wave = Wave{*format, channels, static_cast<int>(rate), {}};
      } else if (tag_is(bytes, at, "data") && !data) {
        // A size past the end (a file cut short, or one written as a stream) is the rest.
        data = {body, std::min(size, left)};
      }

      // Chunks are padded to an even size.
      const std::size_t step = size + (size & 1);
      if (step > left) {
        break;
      }
      at = body + step;
    }

    if (!wave) {
      return failed("a WAV file without a format");
    }
    if (!data) {
      return failed("a WAV file without audio");
    }
    const std::size_t whole = data->second - data->second % wave->frame_bytes();
    if (whole == 0) {
      return failed("a WAV file without audio");
    }
    const auto first = bytes.begin() + static_cast<std::ptrdiff_t>(data->first);
    wave->data.assign(first, first + static_cast<std::ptrdiff_t>(whole));
    return Loaded{std::move(wave), {}};
  }

  Loaded load(const std::filesystem::path& file) {
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(file, error);
    if (error) {
      return failed("the file cannot be read");
    }
    if (size > kMaxFileBytes) {
      return failed(std::format("larger than {} MiB", kMaxFileBytes / (1024 * 1024)));
    }
    std::ifstream in(file, std::ios::binary);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (!in || (size > 0 && !in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size)))) {
      return failed("the file cannot be read");
    }
    return parse_wave(bytes);
  }

  bool heard(const notifications::Notification& notification, notifications::Event event, bool dnd, bool locked) {
    if (event != notifications::Event::Added || notification.suppress_sound || locked) {
      return false;
    }
    return !(dnd && notification.dnd == notifications::DndPolicy::Respect);
  }

  bool counts(const UsbDevice& device) {
    return !device.syspath.empty() && !device.sysname.starts_with("usb") && device.removable != "fixed";
  }

  void UsbGate::present(const UsbDevice& device) {
    if (counts(device)) {
      known_.insert(device.syspath);
    }
  }

  bool UsbGate::quiet(Ms now) const { return silent_ || asleep_ || (quiet_until_ && now < *quiet_until_); }

  UsbGate::Heard UsbGate::added(const UsbDevice& device, Ms now) {
    if (!counts(device) || !known_.insert(device.syspath).second) {
      return Heard::Nothing;
    }
    // Every arrival pushes the next sound back, so a hub's devices coming in one after
    // the other are one sound, at the first.
    const bool repeat = last_inserted_ && now - *last_inserted_ < kUsbRepeatMs;
    last_inserted_ = now;
    return repeat || quiet(now) ? Heard::Nothing : Heard::Inserted;
  }

  UsbGate::Heard UsbGate::removed(const std::string& syspath, Ms now) {
    if (known_.erase(syspath) == 0) {
      return Heard::Nothing;
    }
    const bool repeat = last_removed_ && now - *last_removed_ < kUsbRepeatMs;
    last_removed_ = now;
    return repeat || quiet(now) ? Heard::Nothing : Heard::Removed;
  }

  void UsbGate::sleeping(bool asleep, Ms now) {
    asleep_ = asleep;
    if (!asleep) {
      quiet_until_ = now + kUsbQuietAfterWakeMs;
    }
  }

} // namespace shelly::sound
