#pragma once

#include "core/network.hpp"
#include "services/dbus.hpp"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>
#include <vector>

using GMainContext = struct _GMainContext;

namespace shelly {
  class SerialWorker;
}

namespace shelly::services {

  // Networking through NetworkManager (NET-01 to NET-05; docs/parity/network.md), ported
  // from the reference's src/dbus/network/network_manager_service.cpp and
  // network_secret_agent.cpp, Wi-Fi only.
  //
  //   - NetworkManager is read through its ObjectManager: every object and property is
  //     cached and kept current by NetworkManager's own signals, and the state is worked
  //     out from that cache, with the reference's rules for which connection it
  //     describes (D132). Nothing is fetched by walking devices on every change.
  //   - Every call is asynchronous (NFR-01); so is the rfkill step, on a worker.
  //   - NetworkManager may start late, stop or restart (NFR-04, ARCH-13): the service
  //     then reports itself unavailable, and follows the new instance when it comes.
  //   - A Wi-Fi password goes to NetworkManager and nowhere else (NET-05): it is never
  //     logged or stored here.
  class NetworkService {
  public:
    NetworkService();
    ~NetworkService();
    NetworkService(const NetworkService&) = delete;
    NetworkService& operator=(const NetworkService&) = delete;

    [[nodiscard]] const network::State& state() const { return state_; }
    // Networks in range, one per SSID, the active one first, then by strength.
    [[nodiscard]] const std::vector<network::AccessPoint>& access_points() const { return access_points_; }
    // A saved wired profile could be activated ("reconnect").
    [[nodiscard]] bool can_reconnect_wired() const;

    // Starts a scan on every Wi-Fi device; state().scanning shows it.
    void scan();
    // Switches the radio. `done` reports whether NetworkManager accepted it.
    void set_wireless_enabled(bool enabled, std::function<void(bool)> done = {});
    // Joins a network: a saved one, an open or OWE one, or a new one with `password`.
    void connect(const network::AccessPoint& ap, const std::string& password = {});
    // Joins an 802.1X network with the form's values.
    void
    connect_enterprise(const network::AccessPoint& ap, const network::Enterprise& form, const std::string& password);
    void disconnect();
    void reconnect_wired();
    // Deletes every saved profile of this SSID, disconnecting first if it is the current one.
    void forget(const std::string& ssid);
    // Right click on the widget (D57): the reference's network-toggle.
    void toggle();

    // D54: the last failed attempt, shown in the panel until it is cleared.
    struct Failure {
      std::string ssid;
      std::string text;
    };
    [[nodiscard]] const std::optional<Failure>& failure() const { return failure_; }
    void clear_failure();

    // The secret agent (D53): NetworkManager asking for a Wi-Fi password it lacks.
    struct SecretRequest {
      std::string ssid; // Raw bytes; may be empty.
      std::string setting;
    };
    [[nodiscard]] const std::optional<SecretRequest>& secret_request() const { return secret_; }
    void answer_secret(const std::string& value);
    void decline_secret();
    // While the user types into a prompt they opened themselves, an agent request is
    // declined, so their typing is not thrown away.
    void set_user_prompt_open(bool open) { user_prompt_open_ = open; }

    // Something able to show an agent prompt (a shown Network widget). With none, an
    // agent request is answered "no secrets" at once, so NetworkManager tries elsewhere.
    class PromptHost {
    public:
      explicit PromptHost(NetworkService& service) : service_(service) { ++service_.prompt_hosts_; }
      ~PromptHost() { --service_.prompt_hosts_; }
      PromptHost(const PromptHost&) = delete;
      PromptHost& operator=(const PromptHost&) = delete;

    private:
      NetworkService& service_;
    };

    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }
    // An agent request arrived; the UI opens the panel to show it.
    [[nodiscard]] sigc::signal<void()>& signal_secret_requested() { return signal_secret_requested_; }

  private:
    struct Profile {
      bool fetched = false;
      bool on_disk = true;
      bool wired = false;
      bool hotspot = false;
      std::string ssid;
    };
    struct Attempt {
      std::string ssid;
      std::string device;
      std::string created_profile; // A profile this attempt added: saved on success, deleted on failure.
      std::uint32_t reason = 0;    // The device's failure reason, once seen.
      bool seen = false;           // The active connection has appeared in the cache.
    };

    void schedule_recompute();
    void recompute();
    void on_owner_changed();
    void sync_profiles();
    void fetch_profile(const std::string& path);
    void check_attempts();
    void
    on_signal(const std::string& path, const std::string& interface, const std::string& name, GVariant* parameters);
    void add_and_activate(const network::AccessPoint& ap, GVariant* settings);
    void watch_activation(
        const std::string& active, const std::string& ssid, const std::string& device,
        const std::string& created_profile
    );
    void report_request_error(const std::string& ssid, const dbus::Reply& reply);
    void end_scan();

    // The secret agent.
    void register_agent();
    void unregister_agent();
    void finish_secret(const char* error_name);
    static void on_agent_call(
        GDBusConnection*, const gchar* sender, const gchar* path, const gchar* interface, const gchar* method,
        GVariant* parameters, GDBusMethodInvocation* invocation, gpointer data
    );

    [[nodiscard]] GDBusProxy* object(const std::string& path, const char* interface) const;

    dbus::ObjectManager objects_;
    dbus::Lifetime lifetime_;
    bool owned_ = false;

    network::State state_;
    std::vector<network::AccessPoint> access_points_;
    std::map<std::string, Profile> profiles_; // By object path.
    std::map<std::string, Attempt> attempts_; // By active-connection path.
    std::optional<Failure> failure_;

    std::int64_t scan_baseline_ = 0;
    bool scanning_ = false;
    unsigned int scan_generation_ = 0;
    sigc::connection scan_timer_;

    std::optional<SecretRequest> secret_;
    GDBusMethodInvocation* secret_invocation_ = nullptr;
    std::string secret_connection_path_;
    bool user_prompt_open_ = false;
    int prompt_hosts_ = 0;
    GDBusConnection* agent_connection_ = nullptr;
    guint agent_registration_ = 0;

    sigc::connection recompute_idle_;
    sigc::signal<void()> signal_changed_;
    sigc::signal<void()> signal_secret_requested_;
    GMainContext* context_;
    std::shared_ptr<bool> alive_;
    std::unique_ptr<SerialWorker> worker_;
  };

} // namespace shelly::services
