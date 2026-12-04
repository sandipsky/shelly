#pragma once

#include "core/bluetooth.hpp"
#include "services/dbus.hpp"

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>
#include <vector>

using GMainContext = struct _GMainContext;

namespace shelly {
  class SerialWorker;
}

namespace shelly::services {

  // Bluetooth through BlueZ (BTW-01, BTW-02; docs/parity/bluetooth.md), ported from the
  // reference's src/dbus/bluetooth/bluetooth_service.cpp and bluetooth_agent.cpp.
  //
  //   - BlueZ is read through its ObjectManager; the first adapter is adopted, and only
  //     its devices are listed.
  //   - Everything is asynchronous (NFR-01); the rfkill step runs on a worker.
  //   - bluetoothd may be missing or restart (ARCH-13, NFR-04): the service then reports
  //     no adapter, and takes a fresh look and registers its pairing agent again when
  //     BlueZ returns, which the reference does not.
  class BluetoothService {
  public:
    BluetoothService();
    ~BluetoothService();
    BluetoothService(const BluetoothService&) = delete;
    BluetoothService& operator=(const BluetoothService&) = delete;

    // An adapter exists (WGT-03 otherwise).
    [[nodiscard]] bool available() const { return adapter_.present; }
    [[nodiscard]] const bluetooth::Adapter& adapter() const { return adapter_; }
    [[nodiscard]] const std::vector<bluetooth::Device>& devices() const { return devices_; }
    [[nodiscard]] int connected_count() const;

    // Power on clears an rfkill soft block first.
    void set_powered(bool powered);
    void set_discoverable(bool discoverable);
    // Discovery for 10 seconds; another call renews the window.
    void scan();
    void stop_scan();
    void connect(const std::string& path);
    void disconnect(const std::string& path);
    // Pairs, trusts, then connects the device (D303): the panel's Connect on a device
    // that is not paired yet.
    void pair(const std::string& path);
    void forget(const std::string& path);
    void set_trusted(const std::string& path, bool trusted);

    // [bluetooth] connect_when_enabled, kept as widget.bluetooth.connect_when_enabled.
    void set_connect_when_enabled(bool enabled);

    // The pairing agent's pending question, if any.
    struct Pairing {
      bluetooth::Request kind = bluetooth::Request::Confirmation;
      std::string device_path;
      std::string device_name;
      std::string code;    // The PIN or passkey to show or compare.
      std::string service; // For a service authorisation: its name.
    };
    [[nodiscard]] const std::optional<Pairing>& pairing() const { return pairing_; }
    // Accept, with the typed PIN or passkey where one is asked for.
    void accept_pairing(const std::string& typed = {});
    // For a service authorisation: trust the device, then accept, so BlueZ stops asking.
    void trust_and_accept();
    void reject_pairing();

    // Something able to show a pairing request (a shown Bluetooth widget). With none, a
    // request is refused at once: BlueZ cancels an unanswered one after a few seconds.
    class PromptHost {
    public:
      explicit PromptHost(BluetoothService& service) : service_(service) { ++service_.prompt_hosts_; }
      ~PromptHost() { --service_.prompt_hosts_; }
      PromptHost(const PromptHost&) = delete;
      PromptHost& operator=(const PromptHost&) = delete;

    private:
      BluetoothService& service_;
    };

    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }
    [[nodiscard]] sigc::signal<void()>& signal_pairing_requested() { return signal_pairing_requested_; }

    // connection_notifications (docs/parity/bluetooth.md, "Connection notifications"): a
    // device connected or disconnected on its own, or a connection started here failed.
    // What the shell started itself, and disconnects while the adapter goes off, say nothing.
    struct Notice {
      std::string title;
      std::string body;
      bool error = false;
    };
    [[nodiscard]] sigc::signal<void(const Notice&)>& signal_notice() { return signal_notice_; }

  private:
    void on_changed();
    void schedule_recompute();
    void recompute();
    void call_device(const std::string& path, const char* method, bool mark_connecting);
    // Then runs `then` once BlueZ has answered, whatever the answer.
    void set_trusted(const std::string& path, bool trusted, std::function<void()> then);
    void start_connect_pass();
    void connect_next(unsigned int generation);

    // The agent.
    void register_agent();
    void unregister_agent();
    void answer(GVariant* value);
    void refuse(const char* error_name);
    static void on_agent_call(
        GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar* method, GVariant* parameters,
        GDBusMethodInvocation* invocation, gpointer data
    );

    [[nodiscard]] GDBusProxy* object(const std::string& path, const char* interface) const;

    dbus::ObjectManager objects_;
    dbus::Lifetime lifetime_;
    bool owned_ = false;
    std::string adapter_path_;
    bluetooth::Adapter adapter_;
    std::vector<bluetooth::Device> devices_;
    std::map<std::string, bool> connecting_; // Local marks: a connect or pair is on its way.

    sigc::connection scan_timer_;
    bool scanning_ = false; // Our own discovery session.

    bool connect_when_enabled_ = false;
    bool was_powered_ = false;
    unsigned int pass_generation_ = 0;
    std::deque<std::string> pass_queue_;
    sigc::connection pass_timer_;

    std::optional<Pairing> pairing_;
    GDBusMethodInvocation* pairing_invocation_ = nullptr;
    bool pairing_expects_reply_ = true; // DisplayPasskey has no reply.
    int prompt_hosts_ = 0;
    GDBusConnection* agent_connection_ = nullptr;
    guint agent_registration_ = 0;

    // Connection notices: the last Connected seen per device, and what the shell asked for.
    std::map<std::string, bool> last_connected_;
    std::map<std::string, bool> requested_;
    bool powering_off_ = false;

    sigc::connection recompute_idle_;
    sigc::signal<void()> signal_changed_;
    sigc::signal<void()> signal_pairing_requested_;
    sigc::signal<void(const Notice&)> signal_notice_;
    GMainContext* context_;
    std::shared_ptr<bool> alive_;
    std::unique_ptr<SerialWorker> worker_;
  };

} // namespace shelly::services
