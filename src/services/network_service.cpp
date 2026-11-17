// Ported from the reference's src/dbus/network/network_manager_service.cpp and
// network_secret_agent.cpp. Copyright (c) 2026 noctalia-dev, MIT licence
// (THIRD_PARTY_NOTICES.md).

#include "services/network_service.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/serial_worker.hpp"
#include "services/rfkill.hpp"
#include "shelly_build_config.hpp"

#include <algorithm>
#include <glibmm/main.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"network"};

    constexpr const char* kName = "org.freedesktop.NetworkManager";
    constexpr const char* kManagerPath = "/org/freedesktop/NetworkManager";
    constexpr const char* kManager = "org.freedesktop.NetworkManager";
    constexpr const char* kSettingsPath = "/org/freedesktop/NetworkManager/Settings";
    constexpr const char* kSettings = "org.freedesktop.NetworkManager.Settings";
    constexpr const char* kSettingsConnection = "org.freedesktop.NetworkManager.Settings.Connection";
    constexpr const char* kDevice = "org.freedesktop.NetworkManager.Device";
    constexpr const char* kWireless = "org.freedesktop.NetworkManager.Device.Wireless";
    constexpr const char* kAccessPoint = "org.freedesktop.NetworkManager.AccessPoint";
    constexpr const char* kActive = "org.freedesktop.NetworkManager.Connection.Active";
    constexpr const char* kIp4Config = "org.freedesktop.NetworkManager.IP4Config";
    constexpr const char* kAgentManagerPath = "/org/freedesktop/NetworkManager/AgentManager";
    constexpr const char* kAgentManager = "org.freedesktop.NetworkManager.AgentManager";
    constexpr const char* kAgentPath = "/org/freedesktop/NetworkManager/SecretAgent";
    constexpr const char* kAgent = "org.freedesktop.NetworkManager.SecretAgent";

    // NMDeviceType, NMDeviceState, NMActiveConnectionState, NM80211Mode.
    constexpr std::int64_t kTypeEthernet = 1;
    constexpr std::int64_t kTypeWifi = 2;
    constexpr std::int64_t kTypeModem = 8;
    constexpr std::int64_t kStatePrepare = 40;
    constexpr std::int64_t kStateActivated = 100;
    constexpr std::uint32_t kStateFailed = 120;
    constexpr std::int64_t kActiveActivating = 1;
    constexpr std::int64_t kActiveActivated = 2;
    constexpr std::int64_t kActiveDeactivated = 4;
    constexpr std::int64_t kModeAccessPoint = 3;
    constexpr std::uint32_t kSettingsUnsaved = 0x1;
    constexpr std::uint32_t kUpdateToDisk = 0x1;
    constexpr std::uint32_t kSecretsAllowInteraction = 0x1;

    // A scan that never reports back ends after this long, as in the reference.
    constexpr unsigned int kScanTimeoutSeconds = 30;

    constexpr const char* kAgentXml = R"(
      <node>
        <interface name="org.freedesktop.NetworkManager.SecretAgent">
          <method name="GetSecrets">
            <arg name="connection" type="a{sa{sv}}" direction="in"/>
            <arg name="connection_path" type="o" direction="in"/>
            <arg name="setting_name" type="s" direction="in"/>
            <arg name="hints" type="as" direction="in"/>
            <arg name="flags" type="u" direction="in"/>
            <arg name="secrets" type="a{sa{sv}}" direction="out"/>
          </method>
          <method name="CancelGetSecrets">
            <arg name="connection_path" type="o" direction="in"/>
            <arg name="setting_name" type="s" direction="in"/>
          </method>
          <method name="SaveSecrets">
            <arg name="connection" type="a{sa{sv}}" direction="in"/>
            <arg name="connection_path" type="o" direction="in"/>
          </method>
          <method name="DeleteSecrets">
            <arg name="connection" type="a{sa{sv}}" direction="in"/>
            <arg name="connection_path" type="o" direction="in"/>
          </method>
        </interface>
      </node>)";

    dbus::Variant cached(GDBusProxy* proxy, const char* property) {
      return proxy != nullptr ? dbus::Variant{g_dbus_proxy_get_cached_property(proxy, property)} : nullptr;
    }

    std::int64_t cached_int(GDBusProxy* proxy, const char* property, std::int64_t fallback = 0) {
      return dbus::as_int(cached(proxy, property).get(), fallback);
    }

    std::string cached_string(GDBusProxy* proxy, const char* property) {
      return dbus::as_string(cached(proxy, property).get());
    }

    std::string first_address(GDBusProxy* ip4) {
      if (dbus::Variant data = cached(ip4, "AddressData")) {
        GVariantIter iter;
        g_variant_iter_init(&iter, data.get());
        GVariant* entry = nullptr;
        while ((entry = g_variant_iter_next_value(&iter)) != nullptr) {
          std::string address = dbus::as_string(dbus::lookup(entry, "address").get());
          g_variant_unref(entry);
          if (!address.empty()) {
            return address;
          }
        }
      }
      return {};
    }

    GVariant* empty_settings() { return g_variant_new_array(G_VARIANT_TYPE("{sa{sv}}"), nullptr, 0); }

    // a{sa{sv}} with one setting.
    void add_setting(GVariantBuilder* settings, const char* name, GVariantBuilder* values) {
      g_variant_builder_add(settings, "{sa{sv}}", name, values);
    }

  } // namespace

  NetworkService::NetworkService()
      : objects_(G_BUS_TYPE_SYSTEM, kName, "/org/freedesktop"), context_(g_main_context_ref_thread_default()),
        alive_(std::make_shared<bool>(true)), worker_(std::make_unique<SerialWorker>()) {
    objects_.signal_changed().connect([this] { on_owner_changed(); });
    objects_.signal_properties().connect(
        [this](const std::string&, const std::string&, const std::vector<std::string>&) { schedule_recompute(); }
    );
    objects_.signal_signal().connect(
        [this](const std::string& path, const std::string& interface, const std::string& name, GVariant* parameters) {
          on_signal(path, interface, name, parameters);
        }
    );
  }

  NetworkService::~NetworkService() {
    recompute_idle_.disconnect();
    scan_timer_.disconnect();
    alive_.reset(); // From here on nothing is announced.
    finish_secret("org.freedesktop.NetworkManager.SecretAgent.AgentCanceled");
    unregister_agent();
    worker_.reset();
    g_main_context_unref(context_);
  }

  GDBusProxy* NetworkService::object(const std::string& path, const char* interface) const {
    if (path.empty() || path == "/") {
      return nullptr;
    }
    return objects_.interface(path, interface);
  }

  // ---- Following NetworkManager ------------------------------------------------------------

  void NetworkService::on_owner_changed() {
    const bool owned = objects_.owned();
    if (owned != owned_) {
      owned_ = owned;
      if (owned_) {
        kLog.debug("NetworkManager is on the bus");
        register_agent();
        scan();
      } else {
        kLog.debug("NetworkManager left the bus");
        // A new instance numbers its objects afresh.
        profiles_.clear();
        attempts_.clear();
        end_scan();
        finish_secret("org.freedesktop.NetworkManager.SecretAgent.AgentCanceled");
      }
    }
    schedule_recompute();
  }

  void NetworkService::schedule_recompute() {
    if (recompute_idle_.connected()) {
      return;
    }
    // A burst of property changes is answered by one look at the whole picture.
    recompute_idle_ = Glib::signal_idle().connect([this] {
      recompute();
      return false;
    });
  }

  // ---- The state -----------------------------------------------------------------------------

  void NetworkService::recompute() {
    recompute_idle_.disconnect();
    network::State state;
    std::vector<network::AccessPoint> points;
    state.available = owned_;

    if (owned_) {
      sync_profiles();
      check_attempts();

      GDBusProxy* manager = object(kManagerPath, kManager);
      state.wireless_enabled = dbus::as_bool(cached(manager, "WirelessEnabled").get());

      // Which connection the state describes (docs/parity/network.md, "rebind").
      std::string tracked;
      std::string device;
      const auto physical_link = [&](bool allow_activated) {
        int best = -1;
        for (const std::string& path : objects_.paths_with(kDevice)) {
          GDBusProxy* candidate = object(path, kDevice);
          const std::int64_t type = cached_int(candidate, "DeviceType");
          const std::string active = cached_string(candidate, "ActiveConnection");
          if ((type != kTypeEthernet && type != kTypeWifi && type != kTypeModem) || active.empty() || active == "/") {
            continue;
          }
          const std::int64_t device_state = cached_int(candidate, "State");
          int tier = 0;
          if (allow_activated && device_state == kStateActivated) {
            tier = 2;
          } else if (device_state >= kStatePrepare && device_state < kStateActivated) {
            tier = 1;
          } else {
            continue;
          }
          const int rank = type == kTypeEthernet ? 2 : (type == kTypeWifi ? 1 : 0);
          const int score = tier * 10 + rank;
          if (score > best) {
            best = score;
            tracked = active;
            device = path;
          }
        }
      };
      const std::string primary = cached_string(manager, "PrimaryConnection");
      if (primary.empty() || primary == "/") {
        // Nothing has finished activating: only a device mid-activation is trusted.
        physical_link(false);
      } else {
        GDBusProxy* active = object(primary, kActive);
        const std::string type = cached_string(active, "Type");
        if (type == "vpn" || type == "wireguard") {
          physical_link(true);
        } else {
          tracked = primary;
          const std::vector<std::string> devices = dbus::as_strings(cached(active, "Devices").get());
          device = devices.empty() ? std::string{} : devices.front();
        }
      }

      if (GDBusProxy* active = object(tracked, kActive)) {
        const std::int64_t active_state = cached_int(active, "State");
        state.connected = active_state == kActiveActivated;
        state.resolving = active_state == kActiveActivating;
      }
      if (GDBusProxy* tracked_device = object(device, kDevice)) {
        state.interface_name = cached_string(tracked_device, "Interface");
        switch (cached_int(tracked_device, "DeviceType")) {
        case kTypeWifi:
          state.kind = network::Kind::Wireless;
          break;
        case 1:  // ethernet
        case 10: // bond
        case 11: // VLAN
        case 13: // bridge
        case 15: // team
          state.kind = network::Kind::Wired;
          break;
        default:
          break; // Overlays (WireGuard, tun) and modems must not read as wired.
        }
        state.ipv4 = first_address(object(cached_string(tracked_device, "Ip4Config"), kIp4Config));
        if (state.kind == network::Kind::Wireless) {
          if (GDBusProxy* ap = object(cached_string(object(device, kWireless), "ActiveAccessPoint"), kAccessPoint)) {
            state.ssid = dbus::as_bytes_string(cached(ap, "Ssid").get());
            state.strength = static_cast<int>(cached_int(ap, "Strength"));
            state.frequency_mhz = static_cast<int>(cached_int(ap, "Frequency"));
          }
        }
      }

      // Networks in range, over every Wi-Fi device.
      std::set<std::string> saved;
      std::set<std::string> attempting;
      for (const auto& [path, attempt] : attempts_) {
        attempting.insert(attempt.ssid);
      }
      for (const auto& [path, profile] : profiles_) {
        if (profile.fetched
            && profile.on_disk
            && !profile.hotspot
            && !profile.ssid.empty()
            && !attempting.contains(profile.ssid)) {
          saved.insert(profile.ssid);
        }
      }
      for (const std::string& path : objects_.paths_with(kWireless)) {
        GDBusProxy* wireless = object(path, kWireless);
        state.has_wifi_device = true;
        if (cached_int(wireless, "Mode") == kModeAccessPoint) {
          state.hotspot = true;
          continue;
        }
        if (scanning_) {
          const std::int64_t last = cached_int(wireless, "LastScan");
          if (last > scan_baseline_ || last < 0) {
            scanning_ = false; // The scan reported back.
            scan_timer_.disconnect();
          }
        }
        const std::string active_ap = cached_string(wireless, "ActiveAccessPoint");
        for (const std::string& ap_path : dbus::as_strings(cached(wireless, "AccessPoints").get())) {
          GDBusProxy* ap = object(ap_path, kAccessPoint);
          if (ap == nullptr) {
            continue;
          }
          network::AccessPoint entry;
          entry.ssid = dbus::as_bytes_string(cached(ap, "Ssid").get());
          if (entry.ssid.empty()) {
            continue; // A hidden network cannot be joined from here.
          }
          entry.path = ap_path;
          entry.device = path;
          entry.strength = static_cast<int>(cached_int(ap, "Strength"));
          network::apply_security(
              entry, static_cast<std::uint32_t>(cached_int(ap, "WpaFlags")),
              static_cast<std::uint32_t>(cached_int(ap, "RsnFlags"))
          );
          entry.active = ap_path == active_ap;
          entry.saved = saved.contains(entry.ssid);
          network::merge(points, std::move(entry));
        }
      }
      if (!state.wireless_enabled) {
        end_scan();
      }
      std::ranges::stable_sort(points, [](const network::AccessPoint& a, const network::AccessPoint& b) {
        if (a.active != b.active) {
          return a.active;
        }
        return a.strength > b.strength;
      });
    }
    state.scanning = scanning_;

    if (state == state_ && points == access_points_) {
      return;
    }
    state_ = std::move(state);
    access_points_ = std::move(points);
    signal_changed_.emit();
  }

  bool NetworkService::can_reconnect_wired() const {
    if (!owned_ || (state_.kind == network::Kind::Wired && (state_.connected || state_.resolving))) {
      return false;
    }
    return std::ranges::any_of(profiles_, [](const auto& entry) { return entry.second.wired; });
  }

  // ---- Saved profiles ------------------------------------------------------------------------

  // The cache follows the Settings.Connection objects; each profile's settings are read
  // once, and again when NetworkManager says it was updated.
  void NetworkService::sync_profiles() {
    const std::vector<std::string> paths = objects_.paths_with(kSettingsConnection);
    std::erase_if(profiles_, [&paths](const auto& entry) {
      return std::ranges::find(paths, entry.first) == paths.end();
    });
    for (const std::string& path : paths) {
      Profile& profile = profiles_[path];
      GDBusProxy* proxy = object(path, kSettingsConnection);
      const auto flags = static_cast<std::uint32_t>(cached_int(proxy, "Flags"));
      profile.on_disk = !((flags & kSettingsUnsaved) != 0 && cached_string(proxy, "Filename").empty());
      if (!profile.fetched) {
        profile.fetched = true; // Asked once; the answer fills it in.
        fetch_profile(path);
      }
    }
  }

  void NetworkService::fetch_profile(const std::string& path) {
    dbus::call(
        objects_.connection(), kName, path.c_str(), kSettingsConnection, "GetSettings", nullptr, lifetime_,
        [this, path](dbus::Reply reply) {
          const auto found = profiles_.find(path);
          if (found == profiles_.end() || !reply.ok()) {
            return;
          }
          GVariant* settings = g_variant_get_child_value(reply.reply.get(), 0);
          Profile& profile = found->second;
          profile.wired = false;
          profile.hotspot = false;
          profile.ssid.clear();
          GVariant* connection = g_variant_lookup_value(settings, "connection", G_VARIANT_TYPE_VARDICT);
          if (dbus::as_string(dbus::lookup(connection, "type").get()) == "802-3-ethernet") {
            profile.wired = true;
          }
          GVariant* wireless = g_variant_lookup_value(settings, "802-11-wireless", G_VARIANT_TYPE_VARDICT);
          if (wireless != nullptr) {
            profile.ssid = dbus::as_bytes_string(dbus::lookup(wireless, "ssid").get());
            profile.hotspot = dbus::as_string(dbus::lookup(wireless, "mode").get()) == "ap";
            g_variant_unref(wireless);
          }
          if (connection != nullptr) {
            g_variant_unref(connection);
          }
          g_variant_unref(settings);
          schedule_recompute();
        }
    );
  }

  // ---- Signals -------------------------------------------------------------------------------

  void NetworkService::on_signal(
      const std::string& path, const std::string& interface, const std::string& name, GVariant* parameters
  ) {
    if (interface == kDevice && name == "StateChanged") {
      // Why an activation failed: NetworkManager sends this before it deactivates.
      guint32 now = 0;
      guint32 before = 0;
      guint32 reason = 0;
      g_variant_get(parameters, "(uuu)", &now, &before, &reason);
      if (now == kStateFailed) {
        for (auto& [active, attempt] : attempts_) {
          if (attempt.device == path) {
            attempt.reason = reason;
          }
        }
      }
      return;
    }
    if (interface == kSettingsConnection && name == "Updated") {
      const auto found = profiles_.find(path);
      if (found != profiles_.end()) {
        fetch_profile(path);
      }
    }
  }

  // ---- Activations ---------------------------------------------------------------------------

  void NetworkService::watch_activation(
      const std::string& active, const std::string& ssid, const std::string& device, const std::string& created_profile
  ) {
    if (active.empty() || active == "/") {
      return;
    }
    attempts_[active] = Attempt{ssid, device, created_profile, 0, false};
    schedule_recompute();
  }

  // Success and failure come from each attempt's active connection: activated, or
  // deactivated (or gone) with the device's failure reason.
  void NetworkService::check_attempts() {
    for (auto it = attempts_.begin(); it != attempts_.end();) {
      Attempt& attempt = it->second;
      GDBusProxy* active = object(it->first, kActive);
      std::int64_t state = 0;
      if (active != nullptr) {
        attempt.seen = true;
        state = cached_int(active, "State");
      } else if (attempt.seen) {
        state = kActiveDeactivated; // NetworkManager drops a deactivated connection's object.
      }
      if (state == kActiveActivated) {
        if (!attempt.created_profile.empty()) {
          // The attempt worked: now the profile may go to disk.
          dbus::call(
              objects_.connection(), kName, attempt.created_profile.c_str(), kSettingsConnection, "Update2",
              g_variant_new("(@a{sa{sv}}u@a{sv})", empty_settings(), kUpdateToDisk, g_variant_new("a{sv}", nullptr)),
              lifetime_, [](dbus::Reply reply) {
                if (!reply.ok()) {
                  kLog.warning("cannot save the new network profile: {}", reply.error);
                }
              }
          );
        }
        it = attempts_.erase(it);
        continue;
      }
      if (state == kActiveDeactivated) {
        if (attempt.reason != 0) {
          failure_ = Failure{attempt.ssid, network::failure_text(attempt.reason)};
        }
        if (!attempt.created_profile.empty()) {
          // A mistyped password leaves nothing behind.
          dbus::call(
              objects_.connection(), kName, attempt.created_profile.c_str(), kSettingsConnection, "Delete", nullptr,
              lifetime_
          );
        }
        it = attempts_.erase(it);
        signal_changed_.emit();
        continue;
      }
      ++it;
    }
  }

  void NetworkService::report_request_error(const std::string& ssid, const dbus::Reply& reply) {
    kLog.warning("NetworkManager refused to connect: {}", reply.error);
    failure_ = Failure{ssid, network::request_error_text(reply.error_name, reply.error, reply.timed_out)};
    signal_changed_.emit();
  }

  void NetworkService::clear_failure() {
    if (failure_) {
      failure_.reset();
      signal_changed_.emit();
    }
  }

  void NetworkService::connect(const network::AccessPoint& ap, const std::string& password) {
    if (!owned_ || ap.active) {
      return;
    }
    failure_.reset();
    if (ap.enterprise()) {
      kLog.warning("an 802.1X network needs the sign-in form");
      return;
    }
    if (ap.saved && password.empty()) {
      // A saved network: NetworkManager picks the matching profile.
      dbus::call(
          objects_.connection(), kName, kManagerPath, kManager, "ActivateConnection",
          g_variant_new("(ooo)", "/", ap.device.c_str(), ap.path.c_str()), lifetime_, [this, ap](dbus::Reply reply) {
            if (reply.ok()) {
              const gchar* active = nullptr;
              g_variant_get(reply.reply.get(), "(&o)", &active);
              watch_activation(active, ap.ssid, ap.device, {});
              return;
            }
            if (!ap.needs_credentials()) {
              network::AccessPoint fresh = ap;
              fresh.saved = false;
              connect(fresh); // Open or OWE: try as a new network.
              return;
            }
            report_request_error(ap.ssid, reply);
          }
      );
      return;
    }
    if (ap.needs_credentials() && password.empty()) {
      return; // The panel asks for the password first.
    }
    GVariantBuilder settings;
    g_variant_builder_init(&settings, G_VARIANT_TYPE("a{sa{sv}}"));
    if (ap.secured) {
      GVariantBuilder security;
      g_variant_builder_init(&security, G_VARIANT_TYPE_VARDICT);
      g_variant_builder_add(&security, "{sv}", "key-mgmt", g_variant_new_string(ap.key_management.c_str()));
      if (ap.needs_credentials()) {
        g_variant_builder_add(&security, "{sv}", "psk", g_variant_new_string(password.c_str()));
      }
      add_setting(&settings, "802-11-wireless-security", &security);
    }
    add_and_activate(ap, g_variant_builder_end(&settings));
  }

  void NetworkService::connect_enterprise(
      const network::AccessPoint& ap, const network::Enterprise& form, const std::string& password
  ) {
    if (!owned_
        || !ap.enterprise()
        || ap.key_management == "wpa-eap-suite-b-192"
        || !network::validate(form, password).empty()) {
      return;
    }
    failure_.reset();
    GVariantBuilder settings;
    g_variant_builder_init(&settings, G_VARIANT_TYPE("a{sa{sv}}"));

    GVariantBuilder security;
    g_variant_builder_init(&security, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&security, "{sv}", "key-mgmt", g_variant_new_string("wpa-eap"));
    add_setting(&settings, "802-11-wireless-security", &security);

    GVariantBuilder eap;
    g_variant_builder_init(&eap, G_VARIANT_TYPE_VARDICT);
    const char* methods[] = {form.eap.c_str()};
    g_variant_builder_add(&eap, "{sv}", "eap", g_variant_new_strv(methods, 1));
    g_variant_builder_add(&eap, "{sv}", "identity", g_variant_new_string(form.identity.c_str()));
    g_variant_builder_add(&eap, "{sv}", "phase2-auth", g_variant_new_string(form.inner.c_str()));
    g_variant_builder_add(&eap, "{sv}", "password", g_variant_new_string(password.c_str()));
    // Empty optional strings are left out: NetworkManager treats "" as set.
    if (!form.anonymous_identity.empty()) {
      g_variant_builder_add(&eap, "{sv}", "anonymous-identity", g_variant_new_string(form.anonymous_identity.c_str()));
    }
    if (form.ca_certificate.empty()) {
      g_variant_builder_add(&eap, "{sv}", "system-ca-certs", g_variant_new_boolean(TRUE));
    } else {
      // A path as NetworkManager takes it: "file://" + path + one NUL byte.
      std::string uri = "file://" + form.ca_certificate;
      uri.push_back('\0');
      g_variant_builder_add(
          &eap, "{sv}", "ca-cert", g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, uri.data(), uri.size(), 1)
      );
    }
    if (!form.domain_suffix.empty()) {
      g_variant_builder_add(&eap, "{sv}", "domain-suffix-match", g_variant_new_string(form.domain_suffix.c_str()));
    }
    add_setting(&settings, "802-1x", &eap);
    add_and_activate(ap, g_variant_builder_end(&settings));
  }

  // A new profile, kept in memory until the connection works (persist = memory), then
  // saved to disk; deleted if it fails.
  void NetworkService::add_and_activate(const network::AccessPoint& ap, GVariant* settings) {
    GVariant* owned_settings = g_variant_ref_sink(settings);
    GVariantBuilder options;
    g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&options, "{sv}", "persist", g_variant_new_string("memory"));
    dbus::call(
        objects_.connection(), kName, kManagerPath, kManager, "AddAndActivateConnection2",
        g_variant_new(
            "(@a{sa{sv}}oo@a{sv})", owned_settings, ap.device.c_str(), ap.path.c_str(), g_variant_builder_end(&options)
        ),
        lifetime_, [this, ap, owned_settings](dbus::Reply reply) {
          if (reply.ok()) {
            const gchar* profile = nullptr;
            const gchar* active = nullptr;
            g_variant_get(reply.reply.get(), "(&o&o@a{sv})", &profile, &active, nullptr);
            watch_activation(active, ap.ssid, ap.device, profile);
            g_variant_unref(owned_settings);
            return;
          }
          if (reply.error_name == "org.freedesktop.DBus.Error.UnknownMethod") {
            // NetworkManager before AddAndActivateConnection2: the profile goes to disk at
            // once, and is deleted on failure all the same.
            dbus::call(
                objects_.connection(), kName, kManagerPath, kManager, "AddAndActivateConnection",
                g_variant_new("(@a{sa{sv}}oo)", owned_settings, ap.device.c_str(), ap.path.c_str()), lifetime_,
                [this, ap](dbus::Reply fallback) {
                  if (!fallback.ok()) {
                    report_request_error(ap.ssid, fallback);
                    return;
                  }
                  const gchar* profile = nullptr;
                  const gchar* active = nullptr;
                  g_variant_get(fallback.reply.get(), "(&o&o)", &profile, &active);
                  watch_activation(active, ap.ssid, ap.device, profile);
                }
            );
            g_variant_unref(owned_settings);
            return;
          }
          g_variant_unref(owned_settings);
          report_request_error(ap.ssid, reply);
        }
    );
  }

  void NetworkService::disconnect() {
    if (!owned_) {
      return;
    }
    // Wired: disconnect the device, or autoconnect would bring it straight back.
    std::string active;
    std::string device;
    GDBusProxy* manager = object(kManagerPath, kManager);
    const std::string primary = cached_string(manager, "PrimaryConnection");
    for (const std::string& path : objects_.paths_with(kDevice)) {
      GDBusProxy* candidate = object(path, kDevice);
      if (cached_string(candidate, "Interface") == state_.interface_name && !state_.interface_name.empty()) {
        device = path;
        active = cached_string(candidate, "ActiveConnection");
      }
    }
    const auto done = [](dbus::Reply reply) {
      if (!reply.ok()) {
        kLog.warning("cannot disconnect: {}", reply.error);
      }
    };
    if (state_.kind == network::Kind::Wired && !device.empty()) {
      dbus::call(objects_.connection(), kName, device.c_str(), kDevice, "Disconnect", nullptr, lifetime_, done);
      return;
    }
    if (active.empty() || active == "/") {
      active = primary;
    }
    if (!active.empty() && active != "/") {
      dbus::call(
          objects_.connection(), kName, kManagerPath, kManager, "DeactivateConnection",
          g_variant_new("(o)", active.c_str()), lifetime_, done
      );
    }
  }

  void NetworkService::reconnect_wired() {
    if (!can_reconnect_wired()) {
      return;
    }
    // Each saved wired profile in turn, until NetworkManager takes one.
    auto profiles = std::make_shared<std::vector<std::string>>();
    for (const auto& [path, profile] : profiles_) {
      if (profile.wired) {
        profiles->push_back(path);
      }
    }
    // The chain keeps itself alive through the pending call only, so it ends cleanly.
    using Step = std::function<void(std::size_t)>;
    auto first = std::make_shared<Step>();
    std::weak_ptr<Step> weak = first;
    *first = [this, profiles, weak](std::size_t index) {
      const std::shared_ptr<Step> step = weak.lock();
      if (!step) {
        return;
      }
      if (index >= profiles->size()) {
        kLog.warning("no saved wired connection could be activated");
        return;
      }
      dbus::call(
          objects_.connection(), kName, kManagerPath, kManager, "ActivateConnection",
          g_variant_new("(ooo)", (*profiles)[index].c_str(), "/", "/"), lifetime_, [step, index](dbus::Reply reply) {
            if (!reply.ok()) {
              (*step)(index + 1);
            }
          }
      );
    };
    (*first)(0);
  }

  void NetworkService::forget(const std::string& ssid) {
    if (!owned_) {
      return;
    }
    if (state_.kind == network::Kind::Wireless && state_.connected && state_.ssid == ssid) {
      disconnect();
    }
    for (const auto& [path, profile] : profiles_) {
      if (profile.ssid == ssid && !profile.hotspot) {
        dbus::call(
            objects_.connection(), kName, path.c_str(), kSettingsConnection, "Delete", nullptr, lifetime_,
            [](dbus::Reply reply) {
              if (!reply.ok()) {
                kLog.warning("cannot forget the network: {}", reply.error);
              }
            }
        );
      }
    }
  }

  void NetworkService::toggle() {
    if (!owned_) {
      return;
    }
    const bool busy = state_.connected || state_.resolving;
    if (state_.kind == network::Kind::Wireless && busy) {
      set_wireless_enabled(false);
    } else if (state_.kind == network::Kind::Wired && busy) {
      disconnect();
    } else if (state_.has_wifi_device && !state_.wireless_enabled) {
      set_wireless_enabled(true);
    } else if (can_reconnect_wired()) {
      reconnect_wired();
    }
  }

  void NetworkService::set_wireless_enabled(bool enabled, std::function<void(bool)> done) {
    if (!owned_) {
      if (done) {
        done(false);
      }
      return;
    }
    const auto write = [this, enabled, done] {
      dbus::set_property(
          objects_.connection(), kName, kManagerPath, kManager, "WirelessEnabled", g_variant_new_boolean(enabled),
          lifetime_, [this, enabled, done](dbus::Reply reply) {
            if (!reply.ok()) {
              kLog.warning("cannot switch Wi-Fi: {}", reply.error);
            } else if (enabled) {
              // NetworkManager scans by itself once the device is up; show it scanning.
              scanning_ = true;
              scan_baseline_ = 0;
              for (const std::string& path : objects_.paths_with(kWireless)) {
                scan_baseline_ = std::max(scan_baseline_, cached_int(object(path, kWireless), "LastScan"));
              }
              scan_timer_.disconnect();
              scan_timer_ = Glib::signal_timeout().connect_seconds(
                  [this] {
                    end_scan();
                    schedule_recompute();
                    return false;
                  },
                  kScanTimeoutSeconds
              );
              schedule_recompute();
            }
            if (done) {
              done(reply.ok());
            }
          }
      );
    };
    if (!enabled) {
      write();
      return;
    }
    // On: clear the rfkill soft block first, off the main loop.
    std::weak_ptr<bool> alive = alive_;
    GMainContext* context = context_;
    worker_->post([alive, context, write] {
      rfkill::unblock("wlan");
      post_to_main_context(context, [alive, write] {
        if (!alive.expired()) {
          write();
        }
      });
    });
  }

  // ---- Scanning ------------------------------------------------------------------------------

  void NetworkService::scan() {
    if (!owned_) {
      return;
    }
    const unsigned int generation = ++scan_generation_;
    std::int64_t baseline = 0;
    std::vector<std::string> devices;
    for (const std::string& path : objects_.paths_with(kWireless)) {
      GDBusProxy* wireless = object(path, kWireless);
      if (cached_int(wireless, "Mode") == kModeAccessPoint) {
        continue;
      }
      baseline = std::max(baseline, cached_int(wireless, "LastScan"));
      devices.push_back(path);
    }
    for (const std::string& path : devices) {
      dbus::call(
          objects_.connection(), kName, path.c_str(), kWireless, "RequestScan", g_variant_new("(a{sv})", nullptr),
          lifetime_, [this, generation, baseline](dbus::Reply reply) {
            if (!reply.ok()) {
              // Refused while the device is unavailable, or rate-limited: not worth a warning.
              kLog.debug("scan refused: {}", reply.error);
              return;
            }
            if (generation != scan_generation_ || scanning_) {
              return;
            }
            scanning_ = true;
            scan_baseline_ = baseline;
            scan_timer_.disconnect();
            scan_timer_ = Glib::signal_timeout().connect_seconds(
                [this] {
                  end_scan();
                  schedule_recompute();
                  return false;
                },
                kScanTimeoutSeconds
            );
            schedule_recompute();
          }
      );
    }
  }

  void NetworkService::end_scan() {
    scanning_ = false;
    scan_timer_.disconnect();
  }

  // ---- The secret agent ----------------------------------------------------------------------

  void NetworkService::register_agent() {
    GDBusConnection* connection = objects_.connection();
    if (connection == nullptr) {
      return;
    }
    if (agent_registration_ == 0) {
      static GDBusNodeInfo* info = g_dbus_node_info_new_for_xml(kAgentXml, nullptr);
      static const GDBusInterfaceVTable kVTable = {&NetworkService::on_agent_call, nullptr, nullptr, {}};
      GError* error = nullptr;
      agent_registration_ = g_dbus_connection_register_object(
          connection, kAgentPath, info->interfaces[0], &kVTable, this, nullptr, &error
      );
      if (agent_registration_ == 0) {
        kLog.warning("cannot export the Wi-Fi password agent: {}", error != nullptr ? error->message : "unknown error");
        g_clear_error(&error);
        return;
      }
      agent_connection_ = G_DBUS_CONNECTION(g_object_ref(connection));
    }
    // Shelly's own identifier (REF-22), and no VPN capability: VPN is not part of Shelly.
    dbus::call(
        connection, kName, kAgentManagerPath, kAgentManager, "RegisterWithCapabilities",
        g_variant_new("(su)", SHELLY_APP_ID_SHELL, 0U), lifetime_, [](dbus::Reply reply) {
          if (!reply.ok()) {
            kLog.warning("cannot register the Wi-Fi password agent: {}", reply.error);
          }
        }
    );
  }

  void NetworkService::unregister_agent() {
    if (agent_connection_ == nullptr) {
      return;
    }
    if (owned_) {
      // Fire and forget; NetworkManager also drops an agent whose connection goes away.
      g_dbus_connection_call(
          agent_connection_, kName, kAgentManagerPath, kAgentManager, "Unregister", nullptr, nullptr,
          G_DBUS_CALL_FLAGS_NO_AUTO_START, -1, nullptr, nullptr, nullptr
      );
    }
    g_dbus_connection_unregister_object(agent_connection_, agent_registration_);
    g_object_unref(agent_connection_);
    agent_connection_ = nullptr;
    agent_registration_ = 0;
  }

  void NetworkService::on_agent_call(
      GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar* method, GVariant* parameters,
      GDBusMethodInvocation* invocation, gpointer data
  ) {
    auto* self = static_cast<NetworkService*>(data);
    const std::string name = method;
    const auto no_secrets = [invocation] {
      g_dbus_method_invocation_return_dbus_error(
          invocation, "org.freedesktop.NetworkManager.SecretAgent.NoSecrets", "No secrets available"
      );
    };

    if (name == "GetSecrets") {
      GVariant* connection = nullptr;
      const gchar* path = nullptr;
      const gchar* setting = nullptr;
      guint32 flags = 0;
      g_variant_get(parameters, "(@a{sa{sv}}&o&s@asu)", &connection, &path, &setting, nullptr, &flags);
      const std::string setting_name = setting;
      std::string ssid;
      if (GVariant* wireless = g_variant_lookup_value(connection, "802-11-wireless", G_VARIANT_TYPE_VARDICT)) {
        ssid = dbus::as_bytes_string(dbus::lookup(wireless, "ssid").get());
        g_variant_unref(wireless);
      }
      g_variant_unref(connection);

      const bool wifi = setting_name == "802-11-wireless-security" || setting_name == "802-1x";
      if (!wifi
          || self->secret_invocation_ != nullptr
          || (flags & kSecretsAllowInteraction) == 0
          || self->prompt_hosts_ == 0) {
        no_secrets();
        return;
      }
      if (self->user_prompt_open_) {
        // The user is typing into a prompt of their own: do not throw that away.
        g_dbus_method_invocation_return_dbus_error(
            invocation, "org.freedesktop.NetworkManager.SecretAgent.UserCanceled",
            "The user is busy with another prompt"
        );
        return;
      }
      self->secret_invocation_ = invocation; // Answered when the user does.
      self->secret_connection_path_ = path;
      self->secret_ = SecretRequest{ssid, setting_name};
      kLog.debug("NetworkManager asks for a Wi-Fi password");
      self->signal_changed_.emit();
      self->signal_secret_requested_.emit();
      return;
    }
    if (name == "CancelGetSecrets") {
      const gchar* path = nullptr;
      const gchar* setting = nullptr;
      g_variant_get(parameters, "(&o&s)", &path, &setting);
      if (self->secret_ && self->secret_connection_path_ == path && self->secret_->setting == setting) {
        self->finish_secret("org.freedesktop.NetworkManager.SecretAgent.AgentCanceled");
      }
      g_dbus_method_invocation_return_value(invocation, nullptr);
      return;
    }
    // SaveSecrets, DeleteSecrets: nothing is stored here (D53).
    g_dbus_method_invocation_return_value(invocation, nullptr);
  }

  void NetworkService::answer_secret(const std::string& value) {
    if (secret_invocation_ == nullptr || value.empty()) {
      return;
    }
    GVariantBuilder values;
    g_variant_builder_init(&values, G_VARIANT_TYPE_VARDICT);
    const bool enterprise = secret_->setting == "802-1x";
    g_variant_builder_add(&values, "{sv}", enterprise ? "password" : "psk", g_variant_new_string(value.c_str()));
    GVariantBuilder secrets;
    g_variant_builder_init(&secrets, G_VARIANT_TYPE("a{sa{sv}}"));
    g_variant_builder_add(&secrets, "{sa{sv}}", secret_->setting.c_str(), &values);
    g_dbus_method_invocation_return_value(secret_invocation_, g_variant_new("(a{sa{sv}})", &secrets));
    secret_invocation_ = nullptr;
    secret_.reset();
    secret_connection_path_.clear();
    signal_changed_.emit();
  }

  void NetworkService::decline_secret() { finish_secret("org.freedesktop.NetworkManager.SecretAgent.UserCanceled"); }

  void NetworkService::finish_secret(const char* error_name) {
    if (secret_invocation_ == nullptr) {
      return;
    }
    g_dbus_method_invocation_return_dbus_error(secret_invocation_, error_name, "The request was not answered");
    secret_invocation_ = nullptr;
    secret_.reset();
    secret_connection_path_.clear();
    if (alive_) {
      signal_changed_.emit();
    }
  }

} // namespace shelly::services
