#include "core/bluetooth.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>

namespace shelly::bluetooth {

  Kind kind_of(std::string_view icon, std::uint32_t device_class) {
    // BlueZ derives Icon from the Class of Device or the LE appearance; it decides.
    if (icon == "audio-headset") {
      return Kind::Headset;
    }
    if (icon == "audio-headphones") {
      return Kind::Headphones;
    }
    if (icon == "audio-card" || icon == "audio-speakers") {
      return Kind::Speaker;
    }
    if (icon == "input-mouse") {
      return Kind::Mouse;
    }
    if (icon == "input-keyboard") {
      return Kind::Keyboard;
    }
    if (icon == "phone") {
      return Kind::Phone;
    }
    if (icon == "computer") {
      return Kind::Computer;
    }
    if (icon == "input-gaming") {
      return Kind::Gamepad;
    }
    if (icon == "video-display") {
      return Kind::Tv;
    }

    const std::uint32_t major = (device_class >> 8U) & 0x1FU;
    const std::uint32_t minor = (device_class >> 2U) & 0x3FU;
    switch (major) {
    case 0x01:
      return Kind::Computer;
    case 0x02:
      return Kind::Phone;
    case 0x04: // Audio/video.
      switch (minor) {
      case 0x01:
      case 0x02:
        return Kind::Headset;
      case 0x04:
        return Kind::Microphone;
      case 0x05:
      case 0x07:
        return Kind::Speaker;
      case 0x0A:
      case 0x0B:
        return Kind::Tv;
      default:
        return Kind::Headphones;
      }
    case 0x05: { // Peripheral: keyboard and pointer in the top two bits, the type below.
      const std::uint32_t type = minor & 0x0FU;
      if (type == 0x01 || type == 0x02) {
        return Kind::Gamepad; // Joystick, gamepad.
      }
      if ((minor & 0x10U) != 0) {
        return Kind::Keyboard;
      }
      if ((minor & 0x20U) != 0) {
        return Kind::Mouse;
      }
      return Kind::Unknown;
    }
    case 0x07:
      return Kind::Watch;
    case 0x08:
      return Kind::Gamepad; // Toy.
    default:
      return Kind::Unknown;
    }
  }

  glyphs::Glyph glyph_of(Kind kind) {
    switch (kind) {
    case Kind::Headset:
      return glyphs::glyph("headset");
    case Kind::Headphones:
      return glyphs::glyph("headphones");
    case Kind::Speaker:
      return glyphs::glyph("device-speaker");
    case Kind::Microphone:
      return glyphs::glyph("microphone");
    case Kind::Mouse:
      return glyphs::glyph("mouse-2");
    case Kind::Phone:
      return glyphs::glyph("device-mobile");
    case Kind::Computer:
      return glyphs::glyph("device-laptop");
    case Kind::Gamepad:
      return glyphs::glyph("device-gamepad-2");
    case Kind::Watch:
      return glyphs::glyph("device-watch");
    case Kind::Tv:
      return glyphs::glyph("device-tv");
    case Kind::Keyboard: // The reference's choice for keyboards (DS-32).
    case Kind::Unknown:
      return glyphs::glyph("bluetooth");
    }
    return glyphs::glyph("bluetooth");
  }

  int signal_percent(int rssi) {
    const int clamped = std::clamp(rssi, -100, -40);
    return static_cast<int>(std::lround((clamped + 100) * 100.0 / 60.0));
  }

  int signal_band(int rssi) { return std::min(signal_percent(rssi) / 20, 4); }

  Group group_of(const Device& device) {
    if (device.connected) {
      return Group::Connected;
    }
    return device.paired ? Group::Paired : Group::Available;
  }

  bool panel_before(const Device& a, const Device& b) {
    if (group_of(a) == Group::Available && group_of(b) == Group::Available) {
      if (a.rssi.has_value() != b.rssi.has_value()) {
        return a.rssi.has_value();
      }
      if (a.rssi && b.rssi && signal_band(*a.rssi) != signal_band(*b.rssi)) {
        return signal_band(*a.rssi) > signal_band(*b.rssi);
      }
    }
    if (a.name != b.name) {
      return a.name < b.name;
    }
    return a.path < b.path;
  }

  glyphs::Glyph widget_glyph(const Adapter& adapter, int connected) {
    if (!adapter.powered) {
      return glyphs::glyph("bluetooth-off");
    }
    return connected > 0 ? glyphs::glyph("bluetooth-connected") : glyphs::glyph("bluetooth");
  }

  std::string tooltip(const Adapter& adapter, const std::vector<Device>& devices) {
    if (!adapter.powered) {
      return adapter.blocked ? "Bluetooth blocked" : "Bluetooth off";
    }
    std::vector<const Device*> connected;
    for (const Device& device : devices) {
      if (device.connected) {
        connected.push_back(&device);
      }
    }
    if (connected.empty()) {
      return "Bluetooth on, no devices connected";
    }
    std::string text = connected.size() == 1 ? "Bluetooth on, 1 device connected"
                                             : std::format("Bluetooth on, {} devices connected", connected.size());
    // Then the reference's rows: each device with its battery where known.
    for (const Device* device : connected) {
      text += "\n" + device->name;
      if (device->battery) {
        text += std::format(" · {} %", *device->battery);
      }
    }
    return text;
  }

  std::string prompt_text(Request request, std::string_view service) {
    switch (request) {
    case Request::PinCode:
      return "Enter the PIN shown on the device:";
    case Request::Passkey:
      return "Enter the passkey shown on the device:";
    case Request::DisplayPin:
      return "Enter this PIN on the device:";
    case Request::DisplayPasskey:
      return "Enter this code on the device:";
    case Request::Confirmation:
      return "Confirm that this code matches the one shown on the device:";
    case Request::Authorization:
      return "Accept the incoming pairing request?";
    case Request::Service:
      return std::format("Allow access to service {}?", service);
    }
    return {};
  }

  std::string format_passkey(std::uint32_t passkey) { return std::format("{:06}", passkey % 1000000U); }

  std::optional<std::uint32_t> parse_passkey(std::string_view text) {
    if (text.empty() || text.size() > 6) {
      return std::nullopt;
    }
    std::uint32_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
      return std::nullopt;
    }
    return value;
  }

} // namespace shelly::bluetooth
