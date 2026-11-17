#include "core/network.hpp"

#include <format>
#include <glib.h>

namespace shelly::network {

  void apply_security(AccessPoint& ap, std::uint32_t wpa_flags, std::uint32_t rsn_flags) {
    ap.secured = wpa_flags != 0 || rsn_flags != 0;
    if (!ap.secured) {
      ap.key_management.clear();
      return;
    }
    // Key management from the RSN flags only, in the reference's order.
    if ((rsn_flags & kKeySuiteB192) != 0) {
      ap.key_management = "wpa-eap-suite-b-192";
    } else if ((rsn_flags & kKey8021x) != 0) {
      ap.key_management = "wpa-eap";
    } else if ((rsn_flags & kKeySae) != 0) {
      ap.key_management = "sae";
    } else if ((rsn_flags & (kKeyOwe | kKeyOweTransition)) != 0
               && (rsn_flags & (kKeyPsk | kKey8021x | kKeySae | kKeySuiteB192)) == 0) {
      ap.key_management = "owe";
    } else {
      ap.key_management = "wpa-psk";
    }
  }

  void merge(std::vector<AccessPoint>& list, AccessPoint ap) {
    for (AccessPoint& kept : list) {
      if (kept.ssid != ap.ssid) {
        continue;
      }
      if (ap.active) {
        if (kept.active && kept.strength >= ap.strength) {
          return;
        }
        const bool saved = kept.saved;
        kept = std::move(ap);
        kept.saved = kept.saved || saved;
        return;
      }
      if (!kept.active && ap.strength > kept.strength) {
        const bool saved = kept.saved;
        kept.path = std::move(ap.path);
        kept.device = std::move(ap.device);
        kept.strength = ap.strength;
        kept.secured = ap.secured;
        kept.key_management = std::move(ap.key_management);
        kept.saved = saved || ap.saved;
      }
      return;
    }
    list.push_back(std::move(ap));
  }

  int signal_level(int strength) {
    if (strength >= 80) {
      return 4;
    }
    if (strength >= 60) {
      return 3;
    }
    if (strength >= 35) {
      return 2;
    }
    if (strength >= 15) {
      return 1;
    }
    return 0;
  }

  glyphs::Glyph signal_glyph(int strength) {
    switch (signal_level(strength)) {
    case 4:
      return glyphs::glyph("wifi");
    case 3:
      return glyphs::glyph("wifi-3");
    case 2:
      return glyphs::glyph("wifi-2");
    case 1:
      return glyphs::glyph("wifi-1");
    default:
      return glyphs::glyph("wifi-0");
    }
  }

  glyphs::Glyph glyph(const State& state, bool* spinner) {
    if (spinner != nullptr) {
      *spinner = false;
    }
    if (state.kind == Kind::Wired) {
      if (state.connected) {
        return glyphs::glyph("ethernet");
      }
      if (state.resolving && spinner != nullptr) {
        *spinner = true;
      }
      return glyphs::glyph("ethernet-off");
    }
    if (state.available && !state.has_wifi_device && !state.connected && !state.resolving) {
      return glyphs::glyph("ethernet-off");
    }
    if (!state.wireless_enabled) {
      return glyphs::glyph("wifi-off");
    }
    if (state.hotspot) {
      return glyphs::glyph("access-point");
    }
    if (state.kind == Kind::Unknown) {
      return glyphs::glyph("wifi-question");
    }
    if (state.connected) {
      return signal_glyph(state.strength);
    }
    return glyphs::glyph("wifi-exclamation");
  }

  std::string label(const State& state) {
    if (!state.connected) {
      return {};
    }
    if (state.kind == Kind::Wired) {
      return "Ethernet";
    }
    if (state.kind == Kind::Wireless) {
      return display_ssid(state.ssid);
    }
    return {};
  }

  std::string band(int frequency_mhz) {
    if (frequency_mhz >= 2400 && frequency_mhz <= 2500) {
      return "2.4 GHz";
    }
    if (frequency_mhz >= 4900 && frequency_mhz <= 5924) {
      return "5 GHz";
    }
    if (frequency_mhz >= 5925 && frequency_mhz <= 7125) {
      return "6 GHz";
    }
    if (frequency_mhz >= 57000 && frequency_mhz <= 71000) {
      return "60 GHz";
    }
    return {};
  }

  std::string tooltip(const State& state) {
    if (!state.available) {
      return "Network service unavailable";
    }
    std::string text;
    if (state.connected && state.kind == Kind::Wireless) {
      text = std::format("{} · {} %", display_ssid(state.ssid), state.strength);
      if (const std::string b = band(state.frequency_mhz); !b.empty()) {
        text += " · " + b;
      }
    } else if (state.connected && state.kind == Kind::Wired) {
      text = "Ethernet";
    } else if (state.resolving) {
      text = "Connecting";
    } else {
      text = "Not connected";
    }
    if (state.connected && !state.ipv4.empty()) {
      text += " · " + state.ipv4;
    }
    if (!state.connected && state.has_wifi_device) {
      text += state.wireless_enabled ? " · Wi-Fi on" : " · Wi-Fi off";
    }
    if (!state.has_wifi_device) {
      text += " · No Wi-Fi device";
    }
    return text;
  }

  std::string display_ssid(std::string_view ssid) {
    gchar* valid = g_utf8_make_valid(ssid.data(), static_cast<gssize>(ssid.size()));
    std::string out = valid;
    g_free(valid);
    return out;
  }

  std::string failure_text(std::uint32_t reason) {
    switch (reason) {
    case 7: // no secrets
    case 8: // supplicant disconnected
      return "The password was rejected or not provided.";
    case 11: // supplicant timeout
      return "The network did not respond in time.";
    case 53: // SSID not found
      return "The network is no longer in range.";
    case 5:  // IP configuration unavailable
    case 15: // DHCP start failed
    case 16: // DHCP error
    case 17: // DHCP failed
      return "Connected to the network but could not get an IP address.";
    default:
      return "NetworkManager could not complete the connection.";
    }
  }

  std::string request_error_text(std::string_view error_name, std::string_view message, bool timed_out) {
    if (error_name == "org.freedesktop.NetworkManager.PermissionDenied") {
      // Shelly has no polkit agent of its own (D46).
      return "Not authorized to change network connections. Run a polkit agent, or allow NetworkManager actions in "
             "a polkit rule.";
    }
    if (timed_out
        || error_name == "org.freedesktop.DBus.Error.NoReply"
        || error_name == "org.freedesktop.DBus.Error.Timeout") {
      return "NetworkManager did not answer. An authorization request may be waiting with no polkit agent to answer "
             "it.";
    }
    return std::string{message};
  }

  bool panel_before(const AccessPoint& a, const AccessPoint& b) {
    const int level_a = signal_level(a.strength);
    const int level_b = signal_level(b.strength);
    if (level_a != level_b) {
      return level_a > level_b;
    }
    return a.ssid < b.ssid;
  }

  std::string validate(const Enterprise& form, std::string_view password) {
    if (form.identity.empty()) {
      return "Enter the identity your organization issued you.";
    }
    if (password.empty()) {
      return "Enter your password.";
    }
    if (form.eap == "peap" && form.inner != "mschapv2") {
      return "PEAP requires MSCHAPv2 inner authentication.";
    }
    if (!form.ca_certificate.empty() && !form.ca_certificate.starts_with('/')) {
      return "The certificate path must be absolute, starting with /.";
    }
    return {};
  }

} // namespace shelly::network
