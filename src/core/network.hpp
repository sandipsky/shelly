#pragma once

#include "core/glyphs.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// The pure part of the Network widget and Wi-Fi panel (NET-01 to NET-05;
// docs/parity/network.md): what the state looks like, which network is which, and the
// texts. Unit-tested from plain values.
//
// Ported from the reference's src/dbus/network/network_display.cpp,
// network_manager_security.h and the failure texts of network_manager_service.cpp.
// Copyright (c) 2026 noctalia-dev, MIT licence (THIRD_PARTY_NOTICES.md).
namespace shelly::network {

  enum class Kind { Unknown, Wired, Wireless };

  // What the widget and the panel's first card show.
  struct State {
    bool available = false; // NetworkManager is on the bus.
    bool has_wifi_device = false;
    Kind kind = Kind::Unknown;
    bool connected = false; // The tracked connection is fully activated.
    bool resolving = false; // It is activating.
    bool wireless_enabled = false;
    bool scanning = false;
    bool hotspot = false;
    std::string ssid; // Raw bytes, as NetworkManager has them.
    int strength = 0; // 0 to 100.
    int frequency_mhz = 0;
    std::string ipv4;
    std::string interface_name;

    bool operator==(const State&) const = default;
  };

  // One network in range, merged over access points and devices by SSID.
  struct AccessPoint {
    std::string ssid; // Raw bytes.
    std::string path;
    std::string device;
    int strength = 0;
    bool secured = false;
    std::string key_management; // "wpa-psk", "sae", "owe", "wpa-eap", "wpa-eap-suite-b-192"; empty when open.
    bool active = false;
    bool saved = false;

    [[nodiscard]] bool needs_credentials() const { return secured && key_management != "owe"; }
    [[nodiscard]] bool enterprise() const { return key_management.starts_with("wpa-eap"); }

    bool operator==(const AccessPoint&) const = default;
  };

  // NetworkManager's security flags of an access point.
  inline constexpr std::uint32_t kKeyPsk = 0x100;
  inline constexpr std::uint32_t kKey8021x = 0x200;
  inline constexpr std::uint32_t kKeySae = 0x400;
  inline constexpr std::uint32_t kKeyOwe = 0x800;
  inline constexpr std::uint32_t kKeyOweTransition = 0x1000;
  inline constexpr std::uint32_t kKeySuiteB192 = 0x2000;

  // Secured, and how: from WpaFlags and RsnFlags, as the reference decides it.
  void apply_security(AccessPoint& ap, std::uint32_t wpa_flags, std::uint32_t rsn_flags);

  // Adds `ap` to `list`, one entry per SSID: an active one represents its SSID even when
  // another is stronger; otherwise the strongest does.
  void merge(std::vector<AccessPoint>& list, AccessPoint ap);

  // The five signal levels the glyph shows: 4 (>= 80) down to 0 (< 15).
  [[nodiscard]] int signal_level(int strength);
  [[nodiscard]] glyphs::Glyph signal_glyph(int strength);

  // The widget's glyph (docs/parity/network.md, Glyph). A machine with no Wi-Fi device
  // and nothing connected shows ethernet-off rather than a Wi-Fi question mark (D131).
  // `spinner` is set while a wired link activates: the reference shows a spinner then.
  [[nodiscard]] glyphs::Glyph glyph(const State& state, bool* spinner = nullptr);

  // NET-01: the SSID, or "Ethernet"; empty when not connected.
  [[nodiscard]] std::string label(const State& state);

  // "2.4 GHz", "5 GHz", "6 GHz", "60 GHz"; empty when unknown.
  [[nodiscard]] std::string band(int frequency_mhz);

  // The widget's tooltip: connection name, signal strength and local address (§6.3).
  [[nodiscard]] std::string tooltip(const State& state);

  // An SSID as text: the bytes made valid UTF-8 for display.
  [[nodiscard]] std::string display_ssid(std::string_view ssid);

  // A failed activation: NetworkManager's device state reason as the reference words it.
  [[nodiscard]] std::string failure_text(std::uint32_t reason);
  // A refused request: a D-Bus error name and message as the reference words them.
  [[nodiscard]] std::string request_error_text(std::string_view error_name, std::string_view message, bool timed_out);

  // The Wi-Fi panel's order inside a group: strongest signal level first, then by name.
  // Ordering by the raw percentage would move rows on every scan.
  [[nodiscard]] bool panel_before(const AccessPoint& a, const AccessPoint& b);

  // 802.1X validation, with the reference's messages; empty when the form is complete.
  struct Enterprise {
    std::string eap = "peap";       // "peap" or "ttls"
    std::string inner = "mschapv2"; // "mschapv2", "pap", "mschap", "chap"
    std::string identity;
    std::string anonymous_identity;
    std::string domain_suffix;
    std::string ca_certificate;
  };
  [[nodiscard]] std::string validate(const Enterprise& form, std::string_view password);

} // namespace shelly::network
