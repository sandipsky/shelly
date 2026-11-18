#pragma once

#include "core/notifications.hpp"

#include <deque>
#include <filesystem>
#include <functional>
#include <gio/gio.h>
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

  class AppIndex;

  // Notifications (NOT-01 to NOT-07; docs/parity/notifications.md): the
  // org.freedesktop.Notifications daemon on the session bus, the manager that keeps
  // notifications and their history (core/notifications.hpp), and that history's files.
  //
  //   - The bus name is requested with replacement allowed; while another daemon owns it,
  //     GDBus keeps Shelly queued and hands the name over when that daemon leaves. Shelly
  //     says so once with a toast.
  //   - Images from hints and files are decoded and scaled on a worker (NFR-01). A
  //     Notify that needs one is answered once it is ready; Notify calls are handled in
  //     the order they arrive.
  //   - History lives in $XDG_STATE_HOME/shelly/notification_history.json and
  //     notification_history_assets/ (files 0600, directory 0700; NOT-05), read and
  //     written on the worker.
  //
  // Ported from the reference's src/dbus/notification/notification_service.cpp and
  // src/notification/notification_history_store.cpp, Noctalia 5.5.0, Copyright (c) 2026
  // noctalia-dev, MIT licence (THIRD_PARTY_NOTICES.md).
  class NotificationService {
  public:
    using Notification = notifications::Notification;

    NotificationService(AppIndex& apps, std::filesystem::path state_dir);
    ~NotificationService();
    NotificationService(const NotificationService&) = delete;
    NotificationService& operator=(const NotificationService&) = delete;

    // enable_daemon: own the bus name, or let it go.
    void set_daemon_enabled(bool enabled);
    // Whether Shelly owns org.freedesktop.Notifications right now.
    [[nodiscard]] bool daemon_running() const { return owns_name_; }

    struct Options {
      bool keep_dismissed = true; // keep_dismissed_in_history
      int retention_hours = 0;    // history_retention_hours
    };
    void set_options(const Options& options);
    void set_filters(std::vector<notifications::Filter> filters);

    [[nodiscard]] const notifications::Manager& manager() const { return manager_; }

    // The application's name as toasts and the history show it: its desktop entry's
    // Name, else a readable form of a technical id, else what it sent.
    [[nodiscard]] std::string display_name(const Notification& notification) const;

    // One of Shelly's own notifications: toast-only, never in history.
    struct Internal {
      std::string app_name = "Shelly";
      std::string summary;
      std::string body;
      notifications::Urgency urgency = notifications::Urgency::Normal;
      std::string glyph; // A Tabler glyph name, or empty for the default bell.
      std::int32_t timeout_ms = notifications::kDefaultTimeoutMs;
      std::uint32_t replaces_id = 0;
    };
    std::uint32_t notify(Internal internal);

    // From toasts and the history panel. `token` is an XDG activation token for the
    // application, or empty.
    void dismiss(std::uint32_t id);
    bool invoke(std::uint32_t id, const std::string& key, const std::string& token = {});
    bool reply(std::uint32_t id, const std::string& text, const std::string& token = {});
    // A history entry's dismiss: closes it if live, then removes it.
    void remove(std::uint32_t id);
    // Clear all: closes every live notification and empties the history.
    void clear_all();

    void set_dnd(bool enabled);
    [[nodiscard]] bool dnd() const { return manager_.dnd(); }

    // The history is on screen: everything is seen, and new arrivals too.
    void set_history_shown(bool shown);

    // A toast is hovered or waiting: its notification must not expire meanwhile.
    void pause_expiry(std::uint32_t id);
    void resume_expiry(std::uint32_t id, std::optional<std::int64_t> remaining_ms = std::nullopt);

    // Milliseconds of the monotonic clock the manager uses, for countdowns.
    [[nodiscard]] static std::int64_t now_ms();

    [[nodiscard]] sigc::signal<void(const Notification&, notifications::Event)>& signal_event() {
      return manager_.signal_event();
    }
    // Do Not Disturb or the unread state changed.
    [[nodiscard]] sigc::signal<void()>& signal_state() { return manager_.signal_state(); }
    [[nodiscard]] sigc::signal<void()>& signal_history_changed() { return manager_.signal_history_changed(); }
    // An action of one of Shelly's own notifications.
    [[nodiscard]] sigc::signal<void(std::uint32_t, const std::string&)>& signal_internal_action() {
      return signal_internal_action_;
    }

  private:
    struct Pending;
    struct Decoded;

    void own_name();
    void unown_name();
    static void on_bus_acquired(GDBusConnection* connection, const gchar* name, gpointer data);
    static void on_name_acquired(GDBusConnection* connection, const gchar* name, gpointer data);
    static void on_name_lost(GDBusConnection* connection, const gchar* name, gpointer data);
    static void on_method_call(
        GDBusConnection* connection, const gchar* sender, const gchar* path, const gchar* interface,
        const gchar* method, GVariant* parameters, GDBusMethodInvocation* invocation, gpointer data
    );
    void handle_notify(const gchar* sender, GVariant* parameters, GDBusMethodInvocation* invocation);
    void pump();
    void emit(const std::string& destination, const char* signal, GVariant* parameters);

    void reschedule_expiry();
    void schedule_save();
    void save();
    void load();

    AppIndex& apps_;
    std::filesystem::path state_dir_;
    notifications::Manager manager_;

    // D-Bus.
    bool daemon_enabled_ = false;
    unsigned int owner_id_ = 0;
    GDBusConnection* connection_ = nullptr;
    unsigned int registration_ = 0;
    bool owns_name_ = false;
    bool loss_announced_ = false;
    std::string pending_token_; // For the ActivationToken signal of the action being invoked.

    // Notify calls in arrival order, some waiting for an image.
    std::deque<std::shared_ptr<Pending>> pending_;

    sigc::connection expiry_timer_;
    sigc::connection retention_timer_;
    sigc::connection save_timer_;
    bool loaded_ = false;
    std::set<std::string> written_images_; // Image files known to be on disk.

    sigc::signal<void(std::uint32_t, const std::string&)> signal_internal_action_;
    std::vector<sigc::connection> connections_;

    GMainContext* context_;
    std::shared_ptr<bool> alive_;
    std::unique_ptr<SerialWorker> worker_;
  };

} // namespace shelly::services
