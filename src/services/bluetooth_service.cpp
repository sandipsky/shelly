// Ported from the reference's src/dbus/bluetooth/bluetooth_service.cpp and
// bluetooth_agent.cpp. Copyright (c) 2026 noctalia-dev, MIT licence
// (THIRD_PARTY_NOTICES.md).

#include "services/bluetooth_service.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/serial_worker.hpp"
#include "services/rfkill.hpp"

#include <algorithm>
#include <format>
#include <glibmm/main.h>
#include <string_view>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"bluetooth"};

    constexpr const char* kName = "org.bluez";
    constexpr const char* kAdapter = "org.bluez.Adapter1";
    constexpr const char* kDevice = "org.bluez.Device1";
    constexpr const char* kBattery = "org.bluez.Battery1";
    constexpr const char* kAgentManager = "org.bluez.AgentManager1";
    constexpr const char* kAgentManagerPath = "/org/bluez";
    // Shelly's own path (REF-22).
    constexpr const char* kAgentPath = "/io/shelly/BluetoothAgent";
    constexpr const char* kRejected = "org.bluez.Error.Rejected";
    constexpr const char* kCanceled = "org.bluez.Error.Canceled";
    constexpr std::string_view kAlreadyConnected = "org.bluez.Error.AlreadyConnected";
    constexpr std::string_view kAlreadyExists = "org.bluez.Error.AlreadyExists";

    // The reference's numbers: a scan window per Rescan, and the controller's time to be
    // ready after Powered flips before the connect pass starts.
    constexpr unsigned int kScanSeconds = 10;
    constexpr unsigned int kConnectPassDelaySeconds = 2;

    constexpr const char* kAgentXml = R"(
      <node>
        <interface name="org.bluez.Agent1">
          <method name="Release"/>
          <method name="RequestPinCode">
            <arg name="device" type="o" direction="in"/>
            <arg name="pincode" type="s" direction="out"/>
          </method>
          <method name="DisplayPinCode">
            <arg name="device" type="o" direction="in"/>
            <arg name="pincode" type="s" direction="in"/>
          </method>
          <method name="RequestPasskey">
            <arg name="device" type="o" direction="in"/>
            <arg name="passkey" type="u" direction="out"/>
          </method>
          <method name="DisplayPasskey">
            <arg name="device" type="o" direction="in"/>
            <arg name="passkey" type="u" direction="in"/>
            <arg name="entered" type="q" direction="in"/>
          </method>
          <method name="RequestConfirmation">
            <arg name="device" type="o" direction="in"/>
            <arg name="passkey" type="u" direction="in"/>
          </method>
          <method name="RequestAuthorization">
            <arg name="device" type="o" direction="in"/>
          </method>
          <method name="AuthorizeService">
            <arg name="device" type="o" direction="in"/>
            <arg name="uuid" type="s" direction="in"/>
          </method>
          <method name="Cancel"/>
        </interface>
      </node>)";

    dbus::Variant cached(GDBusProxy* proxy, const char* property) {
      return proxy != nullptr ? dbus::Variant{g_dbus_proxy_get_cached_property(proxy, property)} : nullptr;
    }

    bool typed_kind(bluetooth::Request kind) {
      return kind == bluetooth::Request::PinCode || kind == bluetooth::Request::Passkey;
    }

  } // namespace

  BluetoothService::BluetoothService()
      : objects_(G_BUS_TYPE_SYSTEM, kName, "/"), context_(g_main_context_ref_thread_default()),
        alive_(std::make_shared<bool>(true)), worker_(std::make_unique<SerialWorker>()) {
    objects_.signal_changed().connect([this] { on_changed(); });
    objects_.signal_properties().connect(
        [this](const std::string&, const std::string&, const std::vector<std::string>&) { schedule_recompute(); }
    );
  }

  BluetoothService::~BluetoothService() {
    recompute_idle_.disconnect();
    scan_timer_.disconnect();
    pass_timer_.disconnect();
    alive_.reset();
    refuse(kCanceled);
    unregister_agent();
    worker_.reset();
    g_main_context_unref(context_);
  }

  GDBusProxy* BluetoothService::object(const std::string& path, const char* interface) const {
    return path.empty() ? nullptr : objects_.interface(path, interface);
  }

  int BluetoothService::connected_count() const {
    return static_cast<int>(std::ranges::count_if(devices_, [](const bluetooth::Device& device) {
      return device.connected;
    }));
  }

  void BluetoothService::on_changed() {
    const bool owned = objects_.owned();
    if (owned != owned_) {
      owned_ = owned;
      if (owned_) {
        kLog.debug("BlueZ is on the bus");
        // BlueZ forgets an agent whose owner left, and a restarted bluetoothd knows none.
        register_agent();
      } else {
        kLog.debug("BlueZ left the bus");
        adapter_path_.clear();
        connecting_.clear();
        scanning_ = false;
        scan_timer_.disconnect();
        ++pass_generation_;
        pass_queue_.clear();
        pass_timer_.disconnect();
        refuse(kCanceled);
      }
    }
    schedule_recompute();
  }

  void BluetoothService::schedule_recompute() {
    if (recompute_idle_.connected()) {
      return;
    }
    recompute_idle_ = Glib::signal_idle().connect([this] {
      recompute();
      return false;
    });
  }

  void BluetoothService::recompute() {
    recompute_idle_.disconnect();
    bluetooth::Adapter adapter;
    std::vector<bluetooth::Device> devices;

    if (owned_) {
      // The first adapter; another is adopted only when it goes.
      std::vector<std::string> adapters = objects_.paths_with(kAdapter);
      std::ranges::sort(adapters);
      if (std::ranges::find(adapters, adapter_path_) == adapters.end()) {
        adapter_path_ = adapters.empty() ? std::string{} : adapters.front();
      }
      if (GDBusProxy* proxy = object(adapter_path_, kAdapter)) {
        adapter.present = true;
        adapter.powered = dbus::as_bool(cached(proxy, "Powered").get());
        adapter.blocked = !adapter.powered && dbus::as_string(cached(proxy, "PowerState").get()) == "off-blocked";
        adapter.discoverable = dbus::as_bool(cached(proxy, "Discoverable").get());
        adapter.discovering = dbus::as_bool(cached(proxy, "Discovering").get());
      }

      for (const std::string& path : objects_.paths_with(kDevice)) {
        GDBusProxy* proxy = object(path, kDevice);
        // Only the adopted adapter's devices (docs/parity/bluetooth.md, point 13).
        if (dbus::as_string(cached(proxy, "Adapter").get()) != adapter_path_) {
          continue;
        }
        bluetooth::Device device;
        device.path = path;
        device.address = dbus::as_string(cached(proxy, "Address").get());
        device.name = dbus::as_string(cached(proxy, "Alias").get());
        if (device.name.empty()) {
          device.name = dbus::as_string(cached(proxy, "Name").get());
        }
        if (device.name.empty()) {
          device.name = device.address.empty() ? std::string{"Unknown device"} : device.address;
        }
        device.kind = bluetooth::kind_of(
            dbus::as_string(cached(proxy, "Icon").get()),
            static_cast<std::uint32_t>(dbus::as_int(cached(proxy, "Class").get()))
        );
        device.paired = dbus::as_bool(cached(proxy, "Paired").get());
        device.trusted = dbus::as_bool(cached(proxy, "Trusted").get());
        device.connected = dbus::as_bool(cached(proxy, "Connected").get());
        if (dbus::Variant rssi = cached(proxy, "RSSI")) {
          device.rssi = static_cast<int>(dbus::as_int(rssi.get()));
        }
        if (device.connected) {
          connecting_.erase(path);
          if (dbus::Variant battery = cached(object(path, kBattery), "Percentage")) {
            device.battery = static_cast<int>(dbus::as_int(battery.get()));
          }
        }
        device.connecting = connecting_.contains(path);
        devices.push_back(std::move(device));
      }
    }

    // [bluetooth] connect_when_enabled: on power-on, connect the trusted devices.
    if (adapter.powered && !was_powered_) {
      start_connect_pass();
    }
    if (!adapter.powered) {
      ++pass_generation_;
      pass_queue_.clear();
      pass_timer_.disconnect();
      scanning_ = false;
      scan_timer_.disconnect();
    }
    was_powered_ = adapter.powered;

    // Connection notices (docs/parity/bluetooth.md): a flip of Connected that the shell
    // did not ask for. A device first seen is a baseline, never a flip.
    if (adapter.powered) {
      powering_off_ = false;
    }
    std::map<std::string, bool> connected_now;
    for (const bluetooth::Device& device : devices) {
      connected_now[device.path] = device.connected;
      const auto before = last_connected_.find(device.path);
      if (before == last_connected_.end() || before->second == device.connected) {
        continue;
      }
      const auto asked = requested_.find(device.path);
      if (asked != requested_.end() && asked->second == device.connected) {
        requested_.erase(asked);
        continue;
      }
      if (!device.connected && (!adapter.powered || powering_off_)) {
        continue; // The adapter going off takes its devices with it.
      }
      signal_notice_.emit(
          Notice{std::format("{} {}", device.name, device.connected ? "connected" : "disconnected"), {}, false}
      );
    }
    last_connected_ = std::move(connected_now);
    if (!adapter.powered) {
      requested_.clear();
    }

    if (adapter == adapter_ && devices == devices_) {
      return;
    }
    adapter_ = adapter;
    devices_ = std::move(devices);
    signal_changed_.emit();
  }

  // ---- Actions ---------------------------------------------------------------------------------

  void BluetoothService::set_powered(bool powered) {
    if (!adapter_.present) {
      return;
    }
    powering_off_ = !powered;
    const std::string path = adapter_path_;
    const auto write = [this, path, powered] {
      dbus::set_property(
          objects_.connection(), kName, path.c_str(), kAdapter, "Powered", g_variant_new_boolean(powered), lifetime_,
          [this](dbus::Reply reply) {
            if (!reply.ok()) {
              kLog.warning("cannot switch Bluetooth: {}", reply.error);
              signal_changed_.emit(); // Show the real state again.
            }
          }
      );
    };
    if (!powered) {
      stop_scan();
      write();
      return;
    }
    // A login screen may have left the radio soft-blocked: clear it first, off the loop.
    std::weak_ptr<bool> alive = alive_;
    GMainContext* context = context_;
    worker_->post([alive, context, write] {
      rfkill::unblock("bluetooth");
      post_to_main_context(context, [alive, write] {
        if (!alive.expired()) {
          write();
        }
      });
    });
  }

  void BluetoothService::set_discoverable(bool discoverable) {
    if (!adapter_.present) {
      return;
    }
    dbus::set_property(
        objects_.connection(), kName, adapter_path_.c_str(), kAdapter, "Discoverable",
        g_variant_new_boolean(discoverable), lifetime_, [](dbus::Reply reply) {
          if (!reply.ok()) {
            kLog.warning("cannot change discoverability: {}", reply.error);
          }
        }
    );
  }

  void BluetoothService::scan() {
    if (!adapter_.powered) {
      return;
    }
    if (!scanning_) {
      scanning_ = true;
      dbus::call(
          objects_.connection(), kName, adapter_path_.c_str(), kAdapter, "StartDiscovery", nullptr, lifetime_,
          [this](dbus::Reply reply) {
            if (!reply.ok()) {
              kLog.debug("cannot start a Bluetooth scan: {}", reply.error);
              scanning_ = false;
            }
          }
      );
    }
    // Another Rescan renews the window without starting again.
    scan_timer_.disconnect();
    scan_timer_ = Glib::signal_timeout().connect_seconds(
        [this] {
          stop_scan();
          return false;
        },
        kScanSeconds
    );
  }

  void BluetoothService::stop_scan() {
    scan_timer_.disconnect();
    if (!scanning_) {
      return;
    }
    scanning_ = false;
    // Discovery is counted per client by BlueZ: this ends only Shelly's.
    dbus::call(objects_.connection(), kName, adapter_path_.c_str(), kAdapter, "StopDiscovery", nullptr, lifetime_);
  }

  void BluetoothService::call_device(const std::string& path, const char* method, bool mark_connecting) {
    if (mark_connecting) {
      connecting_[path] = true;
      schedule_recompute();
    }
    const std::string name = method;
    // What this asks for is no surprise when it happens.
    requested_[path] = name != "Disconnect";
    dbus::call(
        objects_.connection(), kName, path.c_str(), kDevice, method, nullptr, lifetime_,
        [this, path, name, mark_connecting](dbus::Reply reply) {
          // Every profile up already (a device that connected itself as pairing ended):
          // the connect has nothing left to do, which is no failure.
          if (!reply.ok() && name == "Connect" && reply.error_name == kAlreadyConnected) {
            reply.error.clear();
          }
          if (!reply.ok() && name == "Pair" && reply.error_name == kAlreadyExists) {
            reply.error.clear(); // Paired by another program meanwhile: go on to connect.
          }
          if (!reply.ok()) {
            kLog.warning("Bluetooth {} failed: {}", name, reply.error);
            connecting_.erase(path);
            requested_.erase(path);
            if (name == "Connect") {
              const auto device = std::ranges::find(devices_, path, &bluetooth::Device::path);
              const std::string device_name = device != devices_.end() ? device->name : std::string{"the device"};
              signal_notice_.emit(Notice{std::format("Could not connect to {}", device_name), reply.error, true});
            }
            schedule_recompute();
            return;
          }
          if (name == "Pair") {
            // Trust the paired device, as the reference does, so it may reconnect and
            // use its services without asking. Then connect it: pairing alone leaves
            // most headsets without their audio profiles, where the reference stops
            // (D303). The row keeps its spinner until Connect answers.
            set_trusted(path, true, [this, path] { call_device(path, "Connect", true); });
          } else if (name == "Connect") {
            // Connected is normally true by now; the mark must not outlive the call.
            connecting_.erase(path);
            schedule_recompute();
          }
          (void)mark_connecting;
        }
    );
  }

  void BluetoothService::connect(const std::string& path) { call_device(path, "Connect", true); }

  void BluetoothService::disconnect(const std::string& path) { call_device(path, "Disconnect", false); }

  void BluetoothService::pair(const std::string& path) { call_device(path, "Pair", true); }

  void BluetoothService::forget(const std::string& path) {
    if (!adapter_.present) {
      return;
    }
    dbus::call(
        objects_.connection(), kName, adapter_path_.c_str(), kAdapter, "RemoveDevice",
        g_variant_new("(o)", path.c_str()), lifetime_, [](dbus::Reply reply) {
          if (!reply.ok()) {
            kLog.warning("cannot forget the device: {}", reply.error);
          }
        }
    );
  }

  void BluetoothService::set_trusted(const std::string& path, bool trusted) { set_trusted(path, trusted, {}); }

  void BluetoothService::set_trusted(const std::string& path, bool trusted, std::function<void()> then) {
    dbus::set_property(
        objects_.connection(), kName, path.c_str(), kDevice, "Trusted", g_variant_new_boolean(trusted), lifetime_,
        [then = std::move(then)](dbus::Reply reply) {
          if (!reply.ok()) {
            kLog.warning("cannot change whether the device is trusted: {}", reply.error);
          }
          if (then) {
            then(); // Whether or not the device could be trusted.
          }
        }
    );
  }

  // ---- The connect pass ------------------------------------------------------------------------

  void BluetoothService::set_connect_when_enabled(bool enabled) {
    connect_when_enabled_ = enabled;
    if (!enabled) {
      ++pass_generation_;
      pass_queue_.clear();
      pass_timer_.disconnect();
    }
  }

  void BluetoothService::start_connect_pass() {
    if (!connect_when_enabled_ || pass_timer_.connected() || !pass_queue_.empty()) {
      return;
    }
    const unsigned int generation = ++pass_generation_;
    // The controller is not ready to connect the instant Powered flips.
    pass_timer_ = Glib::signal_timeout().connect_seconds(
        [this, generation] {
          for (const bluetooth::Device& device : devices_) {
            pass_queue_.push_back(device.path);
          }
          connect_next(generation);
          return false;
        },
        kConnectPassDelaySeconds
    );
  }

  // One device at a time, each after the previous one's Connect replied. Failures are
  // routine misses and stay quiet.
  void BluetoothService::connect_next(unsigned int generation) {
    while (generation == pass_generation_ && !pass_queue_.empty()) {
      const std::string path = pass_queue_.front();
      pass_queue_.pop_front();
      const auto device = std::ranges::find(devices_, path, &bluetooth::Device::path);
      if (device == devices_.end() || !device->paired || !device->trusted || device->connected || device->connecting) {
        continue;
      }
      requested_[path] = true; // The pass is the shell's own doing.
      dbus::call(
          objects_.connection(), kName, path.c_str(), kDevice, "Connect", nullptr, lifetime_,
          [this, generation, path](dbus::Reply reply) {
            if (!reply.ok()) {
              requested_.erase(path);
            }
            connect_next(generation);
          }
      );
      return;
    }
  }

  // ---- The pairing agent -----------------------------------------------------------------------

  void BluetoothService::register_agent() {
    GDBusConnection* connection = objects_.connection();
    if (connection == nullptr) {
      return;
    }
    if (agent_registration_ == 0) {
      static GDBusNodeInfo* info = g_dbus_node_info_new_for_xml(kAgentXml, nullptr);
      static const GDBusInterfaceVTable kVTable = {&BluetoothService::on_agent_call, nullptr, nullptr, {}};
      GError* error = nullptr;
      agent_registration_ = g_dbus_connection_register_object(
          connection, kAgentPath, info->interfaces[0], &kVTable, this, nullptr, &error
      );
      if (agent_registration_ == 0) {
        kLog.warning("cannot export the pairing agent: {}", error != nullptr ? error->message : "unknown error");
        g_clear_error(&error);
        return;
      }
      agent_connection_ = G_DBUS_CONNECTION(g_object_ref(connection));
    }
    dbus::call(
        connection, kName, kAgentManagerPath, kAgentManager, "RegisterAgent",
        g_variant_new("(os)", kAgentPath, "KeyboardDisplay"), lifetime_, [this](dbus::Reply reply) {
          if (!reply.ok()) {
            kLog.warning("cannot register the pairing agent: {}", reply.error);
            return;
          }
          dbus::call(
              objects_.connection(), kName, kAgentManagerPath, kAgentManager, "RequestDefaultAgent",
              g_variant_new("(o)", kAgentPath), lifetime_, [](dbus::Reply answer) {
                if (!answer.ok()) {
                  kLog.debug("not the default pairing agent: {}", answer.error);
                }
              }
          );
        }
    );
  }

  void BluetoothService::unregister_agent() {
    if (agent_connection_ == nullptr) {
      return;
    }
    if (owned_) {
      g_dbus_connection_call(
          agent_connection_, kName, kAgentManagerPath, kAgentManager, "UnregisterAgent",
          g_variant_new("(o)", kAgentPath), nullptr, G_DBUS_CALL_FLAGS_NO_AUTO_START, -1, nullptr, nullptr, nullptr
      );
    }
    g_dbus_connection_unregister_object(agent_connection_, agent_registration_);
    g_object_unref(agent_connection_);
    agent_connection_ = nullptr;
    agent_registration_ = 0;
  }

  void BluetoothService::on_agent_call(
      GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar* method, GVariant* parameters,
      GDBusMethodInvocation* invocation, gpointer data
  ) {
    auto* self = static_cast<BluetoothService*>(data);
    const std::string name = method;

    if (name == "Release") {
      g_dbus_method_invocation_return_value(invocation, nullptr);
      return;
    }
    if (name == "Cancel") {
      // BlueZ gave up on the pending request.
      self->refuse(kCanceled);
      g_dbus_method_invocation_return_value(invocation, nullptr);
      return;
    }

    Pairing request;
    const gchar* device = nullptr;
    bool expects_reply = true;
    if (name == "RequestPinCode") {
      g_variant_get(parameters, "(&o)", &device);
      request.kind = bluetooth::Request::PinCode;
    } else if (name == "DisplayPinCode") {
      const gchar* pin = nullptr;
      g_variant_get(parameters, "(&o&s)", &device, &pin);
      request.kind = bluetooth::Request::DisplayPin;
      request.code = pin;
    } else if (name == "RequestPasskey") {
      g_variant_get(parameters, "(&o)", &device);
      request.kind = bluetooth::Request::Passkey;
    } else if (name == "DisplayPasskey") {
      guint32 passkey = 0;
      guint16 entered = 0;
      g_variant_get(parameters, "(&ouq)", &device, &passkey, &entered);
      request.kind = bluetooth::Request::DisplayPasskey;
      request.code = bluetooth::format_passkey(passkey);
      expects_reply = false;
    } else if (name == "RequestConfirmation") {
      guint32 passkey = 0;
      g_variant_get(parameters, "(&ou)", &device, &passkey);
      request.kind = bluetooth::Request::Confirmation;
      request.code = bluetooth::format_passkey(passkey);
    } else if (name == "RequestAuthorization") {
      g_variant_get(parameters, "(&o)", &device);
      request.kind = bluetooth::Request::Authorization;
    } else if (name == "AuthorizeService") {
      const gchar* uuid = nullptr;
      g_variant_get(parameters, "(&o&s)", &device, &uuid);
      request.kind = bluetooth::Request::Service;
      request.service = bluetooth::service_label(uuid);
    } else {
      g_dbus_method_invocation_return_dbus_error(invocation, kRejected, "Unknown request");
      return;
    }
    request.device_path = device;
    const auto known = std::ranges::find(self->devices_, request.device_path, &bluetooth::Device::path);
    request.device_name = known != self->devices_.end() ? known->name : request.device_path;

    // A repeated DisplayPasskey for the same device only updates the code.
    if (!expects_reply
        && self->pairing_
        && self->pairing_->kind == bluetooth::Request::DisplayPasskey
        && self->pairing_->device_path == request.device_path) {
      g_dbus_method_invocation_return_value(invocation, nullptr);
      self->pairing_ = request;
      self->signal_changed_.emit();
      return;
    }
    const char* refusal = typed_kind(request.kind) ? kCanceled : kRejected;
    if (self->pairing_ || self->prompt_hosts_ == 0) {
      // One request at a time; with nowhere to show it, refuse at once.
      if (expects_reply) {
        g_dbus_method_invocation_return_dbus_error(invocation, refusal, "Another pairing request is pending");
      } else {
        g_dbus_method_invocation_return_value(invocation, nullptr);
      }
      return;
    }
    if (expects_reply) {
      self->pairing_invocation_ = invocation;
    } else {
      g_dbus_method_invocation_return_value(invocation, nullptr);
    }
    self->pairing_expects_reply_ = expects_reply;
    self->pairing_ = std::move(request);
    self->signal_changed_.emit();
    self->signal_pairing_requested_.emit();
  }

  void BluetoothService::answer(GVariant* value) {
    if (pairing_invocation_ != nullptr) {
      g_dbus_method_invocation_return_value(pairing_invocation_, value);
      pairing_invocation_ = nullptr;
    } else if (value != nullptr) {
      g_variant_unref(g_variant_ref_sink(value));
    }
    pairing_.reset();
    if (alive_) {
      signal_changed_.emit();
    }
  }

  void BluetoothService::refuse(const char* error_name) {
    if (!pairing_) {
      return;
    }
    if (pairing_invocation_ != nullptr) {
      g_dbus_method_invocation_return_dbus_error(pairing_invocation_, error_name, "The request was refused");
      pairing_invocation_ = nullptr;
    }
    pairing_.reset();
    if (alive_) {
      signal_changed_.emit();
    }
  }

  void BluetoothService::accept_pairing(const std::string& typed) {
    if (!pairing_) {
      return;
    }
    switch (pairing_->kind) {
    case bluetooth::Request::PinCode:
      if (typed.empty()) {
        return;
      }
      answer(g_variant_new("(s)", typed.c_str()));
      return;
    case bluetooth::Request::Passkey:
      if (const std::optional<std::uint32_t> passkey = bluetooth::parse_passkey(typed)) {
        answer(g_variant_new("(u)", *passkey));
      } else {
        refuse(kCanceled); // Not a number: the reference cancels the pairing.
      }
      return;
    default:
      answer(nullptr);
      return;
    }
  }

  void BluetoothService::trust_and_accept() {
    if (!pairing_ || pairing_->kind != bluetooth::Request::Service) {
      return;
    }
    set_trusted(pairing_->device_path, true);
    answer(nullptr);
  }

  void BluetoothService::reject_pairing() {
    if (!pairing_) {
      return;
    }
    refuse(typed_kind(pairing_->kind) ? kCanceled : kRejected);
  }

} // namespace shelly::services
