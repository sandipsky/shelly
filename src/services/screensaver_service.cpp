// The ScreenSaver interface, the sender tracking and logind's idle block follow Noctalia
// 5.5.0, src/dbus/idle/screensaver_service.cpp. Copyright (c) 2026 noctalia-dev. MIT
// licence; see THIRD_PARTY_NOTICES.md.

#include "services/screensaver_service.hpp"

#include "core/log.hpp"

#include <algorithm>
#include <string_view>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"screensaver"};

    constexpr const char* kBusName = "org.freedesktop.ScreenSaver";
    constexpr const char* kInterface = "org.freedesktop.ScreenSaver";
    // Applications use either path.
    constexpr const char* kObjectPaths[] = {"/org/freedesktop/ScreenSaver", "/ScreenSaver"};

    constexpr const char* kIntrospection = R"(<node>
  <interface name="org.freedesktop.ScreenSaver">
    <method name="Inhibit">
      <arg type="s" name="application_name" direction="in"/>
      <arg type="s" name="reason_for_inhibit" direction="in"/>
      <arg type="u" name="cookie" direction="out"/>
    </method>
    <method name="UnInhibit">
      <arg type="u" name="cookie" direction="in"/>
    </method>
    <signal name="ActiveChanged">
      <arg type="b" name="active"/>
    </signal>
  </interface>
</node>)";

  } // namespace

  ScreenSaverService::ScreenSaverService()
      : logind_(
            G_BUS_TYPE_SYSTEM, "org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager"
        ) {
    owner_id_ = g_bus_own_name(
        G_BUS_TYPE_SESSION, kBusName, G_BUS_NAME_OWNER_FLAGS_NONE, &ScreenSaverService::on_bus_acquired,
        &ScreenSaverService::on_name_acquired, &ScreenSaverService::on_name_lost, this, nullptr
    );
    // A proxy of a well-known name hears only that name's owner, so the cached value can
    // be trusted (the reference reads it again from logind for that reason).
    logind_.signal_changed().connect([this] { follow_logind(); });
    logind_.signal_properties().connect([this](const std::vector<std::string>& names) {
      if (std::ranges::find(names, "BlockInhibited") != names.end()) {
        follow_logind();
      }
    });
  }

  ScreenSaverService::~ScreenSaverService() {
    if (connection_ != nullptr) {
      for (const guint registration : registrations_) {
        g_dbus_connection_unregister_object(connection_, registration);
      }
      if (owner_changes_ != 0) {
        g_dbus_connection_signal_unsubscribe(connection_, owner_changes_);
      }
    }
    if (owner_id_ != 0) {
      g_bus_unown_name(owner_id_);
    }
    if (connection_ != nullptr) {
      g_object_unref(connection_);
    }
  }

  void ScreenSaverService::follow_logind() {
    const std::string blocked = ":" + logind_.get_string("BlockInhibited") + ":";
    const bool idle = logind_.owned() && blocked.find(":idle:") != std::string::npos;
    if (idle == logind_idle_) {
      return;
    }
    logind_idle_ = idle;
    kLog.info("{}", idle ? "systemd idle inhibit active" : "systemd idle inhibit released");
    signal_changed_.emit();
  }

  void ScreenSaverService::set_active(bool active) {
    if (active == active_) {
      return;
    }
    active_ = active;
    if (connection_ == nullptr || !owns_name_) {
      return;
    }
    for (const char* path : kObjectPaths) {
      GError* error = nullptr;
      if (g_dbus_connection_emit_signal(
              connection_, nullptr, path, kInterface, "ActiveChanged", g_variant_new("(b)", active ? TRUE : FALSE),
              &error
          )
          == 0) {
        kLog.debug("ActiveChanged was not sent: {}", error != nullptr ? error->message : "unknown error");
        g_clear_error(&error);
      }
    }
  }

  void ScreenSaverService::on_bus_acquired(GDBusConnection* connection, const gchar*, gpointer data) {
    auto* self = static_cast<ScreenSaverService*>(data);
    static GDBusNodeInfo* info = g_dbus_node_info_new_for_xml(kIntrospection, nullptr);
    static const GDBusInterfaceVTable kVTable = {&ScreenSaverService::on_method_call, nullptr, nullptr, {}};
    if (self->connection_ == nullptr) {
      self->connection_ = G_DBUS_CONNECTION(g_object_ref(connection));
    }
    for (const char* path : kObjectPaths) {
      GError* error = nullptr;
      const guint registration =
          g_dbus_connection_register_object(connection, path, info->interfaces[0], &kVTable, self, nullptr, &error);
      if (registration == 0) {
        kLog.warning("cannot export ScreenSaver at {}: {}", path, error != nullptr ? error->message : "unknown error");
        g_clear_error(&error);
        continue;
      }
      self->registrations_.push_back(registration);
    }
    // A client that leaves the bus loses its inhibits.
    self->owner_changes_ = g_dbus_connection_signal_subscribe(
        connection, "org.freedesktop.DBus", "org.freedesktop.DBus", "NameOwnerChanged", "/org/freedesktop/DBus",
        nullptr, G_DBUS_SIGNAL_FLAGS_NONE, &ScreenSaverService::on_name_owner_changed, self, nullptr
    );
  }

  void ScreenSaverService::on_name_acquired(GDBusConnection*, const gchar*, gpointer data) {
    auto* self = static_cast<ScreenSaverService*>(data);
    self->owns_name_ = true;
    kLog.info("listening on org.freedesktop.ScreenSaver");
  }

  void ScreenSaverService::on_name_lost(GDBusConnection* connection, const gchar*, gpointer data) {
    auto* self = static_cast<ScreenSaverService*>(data);
    self->owns_name_ = false;
    if (connection == nullptr) {
      kLog.warning_once("no-bus", "no session bus: applications cannot hold the screens on");
      return;
    }
    kLog.warning_once(
        "taken", "another program owns org.freedesktop.ScreenSaver; Shelly takes it over when that program leaves"
    );
  }

  void ScreenSaverService::on_method_call(
      GDBusConnection*, const gchar* sender, const gchar*, const gchar*, const gchar* method, GVariant* parameters,
      GDBusMethodInvocation* invocation, gpointer data
  ) {
    auto* self = static_cast<ScreenSaverService*>(data);
    const std::string_view name{method};
    if (name == "Inhibit") {
      const gchar* application = nullptr;
      const gchar* reason = nullptr;
      g_variant_get(parameters, "(&s&s)", &application, &reason);
      const std::uint32_t id = self->next_cookie_++;
      self->cookies_.push_back(
          Cookie{
              .id = id,
              .application = application != nullptr ? application : "",
              .reason = reason != nullptr ? reason : "",
              .owner = sender != nullptr ? sender : "",
          }
      );
      kLog.debug(
          "inhibit {} from {} ({}): {}", id, self->cookies_.back().application, self->cookies_.back().owner,
          self->cookies_.back().reason
      );
      g_dbus_method_invocation_return_value(invocation, g_variant_new("(u)", id));
      self->signal_changed_.emit();
      return;
    }
    if (name == "UnInhibit") {
      std::uint32_t id = 0;
      g_variant_get(parameters, "(u)", &id);
      const auto found = std::ranges::find(self->cookies_, id, &Cookie::id);
      g_dbus_method_invocation_return_value(invocation, nullptr);
      if (found == self->cookies_.end()) {
        kLog.debug("uninhibit of an unknown cookie {} from {}", id, sender != nullptr ? sender : "?");
        return;
      }
      kLog.debug("uninhibit {} from {}", id, found->application);
      self->cookies_.erase(found);
      self->signal_changed_.emit();
      return;
    }
    g_dbus_method_invocation_return_dbus_error(
        invocation, "org.freedesktop.DBus.Error.UnknownMethod", "No such method on org.freedesktop.ScreenSaver"
    );
  }

  void ScreenSaverService::on_name_owner_changed(
      GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar*, GVariant* parameters, gpointer data
  ) {
    auto* self = static_cast<ScreenSaverService*>(data);
    const gchar* name = nullptr;
    const gchar* old_owner = nullptr;
    const gchar* new_owner = nullptr;
    g_variant_get(parameters, "(&s&s&s)", &name, &old_owner, &new_owner);
    if (new_owner == nullptr || new_owner[0] != '\0' || old_owner == nullptr || old_owner[0] == '\0') {
      return;
    }
    const std::string gone{old_owner};
    const std::size_t removed =
        std::erase_if(self->cookies_, [&gone](const Cookie& cookie) { return cookie.owner == gone; });
    if (removed > 0) {
      kLog.info("cleared {} inhibit(s) of {}, which left the bus", removed, gone);
      self->signal_changed_.emit();
    }
  }

} // namespace shelly::services
