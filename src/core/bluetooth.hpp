#pragma once

#include "core/glyphs.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The pure part of the Bluetooth widget and panel (BTW-01, BTW-02;
// docs/parity/bluetooth.md): device kinds and glyphs, signal levels, order, texts.
// Unit-tested from plain values.
//
// Ported from the reference's src/dbus/bluetooth/bluetooth_service.cpp (classification)
// and src/shell/control_center/tabs/bluetooth_tab.cpp (glyphs, order).
// Copyright (c) 2026 noctalia-dev, MIT licence (THIRD_PARTY_NOTICES.md).
namespace shelly::bluetooth {

  enum class Kind {
    Unknown,
    Headset,
    Headphones,
    Speaker,
    Microphone,
    Mouse,
    Keyboard,
    Phone,
    Computer,
    Gamepad,
    Watch,
    Tv,
  };

  // From BlueZ's Device1.Icon, else its Class of Device. The Class fallback follows the
  // Bluetooth assigned numbers rather than the reference's misreading of the peripheral
  // minor class (docs/parity/bluetooth.md, point 12; D134).
  [[nodiscard]] Kind kind_of(std::string_view icon, std::uint32_t device_class);

  [[nodiscard]] glyphs::Glyph glyph_of(Kind kind);

  struct Device {
    std::string path;
    std::string address;
    std::string name; // Alias, else Name, else the address.
    Kind kind = Kind::Unknown;
    bool paired = false;
    bool trusted = false;
    bool connected = false;
    bool connecting = false;    // A connect or pair from Shelly is on its way.
    std::optional<int> rssi;    // dBm, while BlueZ reports one.
    std::optional<int> battery; // Percent, while connected and reported.

    bool operator==(const Device&) const = default;
  };

  // Signal strength as a percentage: RSSI clamped to -100 to -40 dBm.
  [[nodiscard]] int signal_percent(int rssi);
  // One of five bands, 0 to 4, for ordering.
  [[nodiscard]] int signal_band(int rssi);

  enum class Group { Connected, Paired, Available };
  [[nodiscard]] Group group_of(const Device& device);

  // The panel's order inside a group: Connected and Paired by name; Available by signal
  // band, strongest first, devices without a signal last, then by name.
  [[nodiscard]] bool panel_before(const Device& a, const Device& b);

  struct Adapter {
    bool present = false;
    bool powered = false;
    bool blocked = false; // rfkill soft block, or PowerState "off-blocked".
    bool discoverable = false;
    bool discovering = false;

    bool operator==(const Adapter&) const = default;
  };

  // The widget's glyph: off, connected to something, or on.
  [[nodiscard]] glyphs::Glyph widget_glyph(const Adapter& adapter, int connected);

  // The widget's tooltip (§6.3: state and connected device count; D135).
  [[nodiscard]] std::string tooltip(const Adapter& adapter, const std::vector<Device>& devices);

  // What the pairing agent asks (docs/parity/bluetooth.md, Pairing agent).
  enum class Request {
    PinCode,    // Type the PIN shown on the device.
    Passkey,    // Type the passkey shown on the device.
    DisplayPin, // Show a PIN to type on the device.
    DisplayPasskey,
    Confirmation,  // Compare a code.
    Authorization, // An incoming pairing.
    Service,       // A paired, untrusted device wants a service.
  };

  [[nodiscard]] std::string prompt_text(Request request, std::string_view service = {});
  // A passkey as the six digits a device shows.
  [[nodiscard]] std::string format_passkey(std::uint32_t passkey);
  // A typed passkey: digits only, at most 999999.
  [[nodiscard]] std::optional<std::uint32_t> parse_passkey(std::string_view text);

  // The short id of a UUID on the Bluetooth base, or of a bare four-digit one.
  [[nodiscard]] std::optional<std::uint16_t> uuid_short_id(std::string_view uuid);
  // "Audio Sink", "0x1234", or the UUID in lower case.
  [[nodiscard]] std::string service_label(std::string_view uuid);

} // namespace shelly::bluetooth
