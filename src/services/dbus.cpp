#include "services/dbus.hpp"

#include "core/log.hpp"

#include <utility>

namespace shelly::dbus {

  namespace {

    constexpr log::Domain kLog{"dbus"};

    struct PendingCall {
      ReplyHandler done;
      GCancellable* cancellable; // Referenced: the owner's Lifetime may be gone by now.
    };

    void finish_call(GObject* source, GAsyncResult* result, gpointer data) {
      std::unique_ptr<PendingCall> pending{static_cast<PendingCall*>(data)};
      GError* error = nullptr;
      GVariant* reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
      const bool cancelled = g_cancellable_is_cancelled(pending->cancellable) != 0
          || (error != nullptr && g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED));
      g_object_unref(pending->cancellable);
      if (cancelled) {
        // The owner is gone: nobody to tell.
        if (reply != nullptr) {
          g_variant_unref(reply);
        }
        g_clear_error(&error);
        return;
      }

      Reply out;
      out.reply = own(reply);
      if (error != nullptr) {
        out.timed_out = g_error_matches(error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT) != 0;
        if (gchar* name = g_dbus_error_get_remote_error(error)) {
          out.error_name = name;
          g_free(name);
        }
        g_dbus_error_strip_remote_error(error);
        out.error = error->message != nullptr && *error->message != '\0' ? error->message : "D-Bus call failed";
        g_error_free(error);
      }
      if (pending->done) {
        pending->done(std::move(out));
      }
    }

    // A failure that has to be reported without a call, after the current handler has
    // returned, so callers never see their handler run from inside call().
    void fail_later(const Lifetime& lifetime, ReplyHandler done, std::string message) {
      if (!done) {
        return;
      }
      auto* pending = new PendingCall{std::move(done), G_CANCELLABLE(g_object_ref(lifetime.cancellable()))};
      auto* text = new std::string(std::move(message));
      struct Job {
        PendingCall* pending;
        std::string* text;
      };
      g_idle_add_once(
          [](gpointer job_data) {
            std::unique_ptr<Job> job{static_cast<Job*>(job_data)};
            std::unique_ptr<PendingCall> call{job->pending};
            std::unique_ptr<std::string> text_owner{job->text};
            const bool cancelled = g_cancellable_is_cancelled(call->cancellable) != 0;
            g_object_unref(call->cancellable);
            if (!cancelled) {
              Reply reply;
              reply.error = *text_owner;
              call->done(std::move(reply));
            }
          },
          new Job{pending, text}
      );
    }

    std::vector<std::string> invalidated_names(const gchar* const* invalidated) {
      std::vector<std::string> names;
      for (const gchar* const* name = invalidated; name != nullptr && *name != nullptr; ++name) {
        names.emplace_back(*name);
      }
      return names;
    }

  } // namespace

  // ---- Values ----------------------------------------------------------------------------

  Variant own(GVariant* value) {
    if (value != nullptr) {
      g_variant_ref_sink(value);
    }
    return Variant{value};
  }

  Variant share(GVariant* value) { return Variant{value != nullptr ? g_variant_ref(value) : nullptr}; }

  bool as_bool(GVariant* value, bool fallback) {
    if (value == nullptr || !g_variant_is_of_type(value, G_VARIANT_TYPE_BOOLEAN)) {
      return fallback;
    }
    return g_variant_get_boolean(value) != 0;
  }

  double as_double(GVariant* value, double fallback) {
    if (value == nullptr) {
      return fallback;
    }
    if (g_variant_is_of_type(value, G_VARIANT_TYPE_DOUBLE)) {
      return g_variant_get_double(value);
    }
    return static_cast<double>(as_int(value, static_cast<std::int64_t>(fallback)));
  }

  std::int64_t as_int(GVariant* value, std::int64_t fallback) {
    if (value == nullptr) {
      return fallback;
    }
    switch (*g_variant_get_type_string(value)) {
    case 'y':
      return g_variant_get_byte(value);
    case 'n':
      return g_variant_get_int16(value);
    case 'q':
      return g_variant_get_uint16(value);
    case 'i':
      return g_variant_get_int32(value);
    case 'u':
      return g_variant_get_uint32(value);
    case 'x':
      return g_variant_get_int64(value);
    case 't':
      return static_cast<std::int64_t>(g_variant_get_uint64(value));
    case 'b':
      return g_variant_get_boolean(value) != 0 ? 1 : 0;
    default:
      return fallback;
    }
  }

  std::string as_string(GVariant* value, std::string fallback) {
    if (value == nullptr
        || !(
            g_variant_is_of_type(value, G_VARIANT_TYPE_STRING)
            || g_variant_is_of_type(value, G_VARIANT_TYPE_OBJECT_PATH)
            || g_variant_is_of_type(value, G_VARIANT_TYPE_SIGNATURE)
        )) {
      return fallback;
    }
    return g_variant_get_string(value, nullptr);
  }

  std::vector<std::string> as_strings(GVariant* value) {
    std::vector<std::string> out;
    if (value == nullptr
        || !(
            g_variant_is_of_type(value, G_VARIANT_TYPE_STRING_ARRAY)
            || g_variant_is_of_type(value, G_VARIANT_TYPE_OBJECT_PATH_ARRAY)
        )) {
      return out;
    }
    GVariantIter iter;
    g_variant_iter_init(&iter, value);
    const gchar* item = nullptr;
    while (g_variant_iter_next(&iter, g_variant_is_of_type(value, G_VARIANT_TYPE_STRING_ARRAY) ? "&s" : "&o", &item)) {
      out.emplace_back(item);
    }
    return out;
  }

  std::string as_bytes_string(GVariant* value) {
    if (value == nullptr || !g_variant_is_of_type(value, G_VARIANT_TYPE_BYTESTRING)) {
      return {};
    }
    gsize size = 0;
    const auto* bytes = static_cast<const char*>(g_variant_get_fixed_array(value, &size, 1));
    return bytes != nullptr ? std::string(bytes, size) : std::string{};
  }

  Variant lookup(GVariant* dictionary, const char* key) {
    if (dictionary == nullptr || !g_variant_is_of_type(dictionary, G_VARIANT_TYPE_VARDICT)) {
      return nullptr;
    }
    return Variant{g_variant_lookup_value(dictionary, key, nullptr)};
  }

  std::vector<std::string> changed_names(GVariant* changed, const gchar* const* invalidated) {
    std::vector<std::string> names = invalidated_names(invalidated);
    if (changed != nullptr && g_variant_is_of_type(changed, G_VARIANT_TYPE_VARDICT)) {
      GVariantIter iter;
      g_variant_iter_init(&iter, changed);
      const gchar* key = nullptr;
      GVariant* value = nullptr;
      while (g_variant_iter_next(&iter, "{&sv}", &key, &value)) {
        names.emplace_back(key);
        g_variant_unref(value);
      }
    }
    return names;
  }

  // ---- Calls -----------------------------------------------------------------------------

  Lifetime::Lifetime() : cancellable_(g_cancellable_new()) {}

  Lifetime::~Lifetime() {
    g_cancellable_cancel(cancellable_);
    g_object_unref(cancellable_);
  }

  void call(
      GDBusConnection* connection, const char* bus_name, const char* object_path, const char* interface,
      const char* method, GVariant* parameters, const Lifetime& lifetime, ReplyHandler done, int timeout_ms
  ) {
    if (connection == nullptr) {
      if (parameters != nullptr) {
        g_variant_unref(g_variant_ref_sink(parameters));
      }
      fail_later(lifetime, std::move(done), "not connected to the bus");
      return;
    }
    auto* pending = new PendingCall{std::move(done), G_CANCELLABLE(g_object_ref(lifetime.cancellable()))};
    g_dbus_connection_call(
        connection, bus_name, object_path, interface, method, parameters, nullptr, G_DBUS_CALL_FLAGS_NO_AUTO_START,
        timeout_ms, lifetime.cancellable(), finish_call, pending
    );
  }

  void set_property(
      GDBusConnection* connection, const char* bus_name, const char* object_path, const char* interface,
      const char* property, GVariant* value, const Lifetime& lifetime, ReplyHandler done
  ) {
    call(
        connection, bus_name, object_path, "org.freedesktop.DBus.Properties", "Set",
        g_variant_new("(ssv)", interface, property, value), lifetime, std::move(done)
    );
  }

  // ---- Proxy -----------------------------------------------------------------------------

  Proxy::Proxy(GBusType bus, std::string name, std::string object_path, std::string interface)
      : name_(std::move(name)), object_path_(std::move(object_path)), interface_(std::move(interface)),
        alive_(std::make_shared<bool>(true)) {
    g_dbus_proxy_new_for_bus(
        bus,
        static_cast<GDBusProxyFlags>(
            G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START | G_DBUS_PROXY_FLAGS_GET_INVALIDATED_PROPERTIES
        ),
        nullptr, name_.c_str(), object_path_.c_str(), interface_.c_str(), lifetime_.cancellable(), &Proxy::on_created,
        new Creation{this, alive_}
    );
  }

  Proxy::~Proxy() {
    alive_.reset();
    if (proxy_ != nullptr) {
      g_signal_handlers_disconnect_by_data(proxy_, this);
      g_object_unref(proxy_);
    }
  }

  void Proxy::on_created(GObject* /*source*/, GAsyncResult* result, gpointer data) {
    std::unique_ptr<Creation> creation{static_cast<Creation*>(data)};
    GError* error = nullptr;
    GDBusProxy* proxy = g_dbus_proxy_new_for_bus_finish(result, &error);
    if (creation->alive.expired()) {
      if (proxy != nullptr) {
        g_object_unref(proxy);
      }
      g_clear_error(&error);
      return;
    }
    Proxy* self = creation->self;
    if (proxy == nullptr) {
      kLog.debug(
          "cannot create a proxy for {} {}: {}", self->name_, self->object_path_,
          error != nullptr ? error->message : "unknown error"
      );
      g_clear_error(&error);
      return;
    }
    self->proxy_ = proxy;
    g_signal_connect(proxy, "g-properties-changed", G_CALLBACK(&Proxy::on_properties_changed), self);
    g_signal_connect(proxy, "g-signal", G_CALLBACK(&Proxy::on_signal), self);
    g_signal_connect(proxy, "notify::g-name-owner", G_CALLBACK(&Proxy::on_owner), self);
    self->signal_changed_.emit();
  }

  bool Proxy::owned() const {
    if (proxy_ == nullptr) {
      return false;
    }
    gchar* owner = g_dbus_proxy_get_name_owner(proxy_);
    const bool owned = owner != nullptr;
    g_free(owner);
    return owned;
  }

  Variant Proxy::property(const char* name) const {
    if (proxy_ == nullptr) {
      return nullptr;
    }
    return Variant{g_dbus_proxy_get_cached_property(proxy_, name)};
  }

  bool Proxy::get_bool(const char* name, bool fallback) const { return as_bool(property(name).get(), fallback); }

  double Proxy::get_double(const char* name, double fallback) const {
    return as_double(property(name).get(), fallback);
  }

  std::int64_t Proxy::get_int(const char* name, std::int64_t fallback) const {
    return as_int(property(name).get(), fallback);
  }

  std::string Proxy::get_string(const char* name, std::string fallback) const {
    return as_string(property(name).get(), std::move(fallback));
  }

  std::vector<std::string> Proxy::get_strings(const char* name) const { return as_strings(property(name).get()); }

  GDBusConnection* Proxy::connection() const {
    return proxy_ != nullptr ? g_dbus_proxy_get_connection(proxy_) : nullptr;
  }

  void Proxy::call(const char* method, GVariant* parameters, ReplyHandler done, int timeout_ms) {
    dbus::call(
        connection(), name_.c_str(), object_path_.c_str(), interface_.c_str(), method, parameters, lifetime_,
        std::move(done), timeout_ms
    );
  }

  void Proxy::set(const char* property, GVariant* value, ReplyHandler done) {
    set_property(
        connection(), name_.c_str(), object_path_.c_str(), interface_.c_str(), property, value, lifetime_,
        std::move(done)
    );
  }

  void Proxy::on_properties_changed(GDBusProxy*, GVariant* changed, GStrv invalidated, gpointer data) {
    auto* self = static_cast<Proxy*>(data);
    self->signal_properties_.emit(changed_names(changed, invalidated));
  }

  void Proxy::on_signal(GDBusProxy*, const gchar*, const gchar* signal, GVariant* parameters, gpointer data) {
    auto* self = static_cast<Proxy*>(data);
    self->signal_signal_.emit(signal, parameters);
  }

  void Proxy::on_owner(GObject*, GParamSpec*, gpointer data) {
    auto* self = static_cast<Proxy*>(data);
    self->signal_changed_.emit();
  }

  // ---- Object manager ------------------------------------------------------------------------

  ObjectManager::ObjectManager(GBusType bus, std::string name, std::string path)
      : name_(std::move(name)), path_(std::move(path)), alive_(std::make_shared<bool>(true)) {
    g_dbus_object_manager_client_new_for_bus(
        bus, G_DBUS_OBJECT_MANAGER_CLIENT_FLAGS_DO_NOT_AUTO_START, name_.c_str(), path_.c_str(), nullptr, nullptr,
        nullptr, lifetime_.cancellable(), &ObjectManager::on_created, new Creation{this, alive_}
    );
  }

  ObjectManager::~ObjectManager() {
    alive_.reset();
    if (manager_ != nullptr) {
      for (const gulong handler : handlers_) {
        g_signal_handler_disconnect(manager_, handler);
      }
      g_object_unref(manager_);
    }
  }

  void ObjectManager::on_created(GObject* /*source*/, GAsyncResult* result, gpointer data) {
    std::unique_ptr<Creation> creation{static_cast<Creation*>(data)};
    GError* error = nullptr;
    GDBusObjectManager* manager = g_dbus_object_manager_client_new_for_bus_finish(result, &error);
    if (creation->alive.expired()) {
      if (manager != nullptr) {
        g_object_unref(manager);
      }
      g_clear_error(&error);
      return;
    }
    ObjectManager* self = creation->self;
    if (manager == nullptr) {
      kLog.debug(
          "cannot follow the objects of {}: {}", self->name_, error != nullptr ? error->message : "unknown error"
      );
      g_clear_error(&error);
      return;
    }
    self->manager_ = manager;

    const auto changed = +[](gpointer owner) { static_cast<ObjectManager*>(owner)->signal_changed_.emit(); };
    self->handlers_.push_back(g_signal_connect_swapped(manager, "object-added", G_CALLBACK(changed), self));
    self->handlers_.push_back(g_signal_connect_swapped(manager, "object-removed", G_CALLBACK(changed), self));
    self->handlers_.push_back(g_signal_connect_swapped(manager, "interface-added", G_CALLBACK(changed), self));
    self->handlers_.push_back(g_signal_connect_swapped(manager, "interface-removed", G_CALLBACK(changed), self));
    self->handlers_.push_back(g_signal_connect_swapped(manager, "notify::name-owner", G_CALLBACK(changed), self));

    const auto properties = +[](GDBusObjectManagerClient*, GDBusObjectProxy* object, GDBusProxy* interface,
                                GVariant* changed_properties, GStrv invalidated, gpointer owner_data) {
      auto* owner = static_cast<ObjectManager*>(owner_data);
      owner->signal_properties_.emit(
          g_dbus_object_get_object_path(G_DBUS_OBJECT(object)), g_dbus_proxy_get_interface_name(interface),
          changed_names(changed_properties, invalidated)
      );
    };
    self->handlers_.push_back(
        g_signal_connect(manager, "interface-proxy-properties-changed", G_CALLBACK(properties), self)
    );

    const auto signal = +[](GDBusObjectManagerClient*, GDBusObjectProxy* object, GDBusProxy* interface,
                            const gchar* /*sender*/, const gchar* name, GVariant* parameters, gpointer owner_data) {
      auto* owner = static_cast<ObjectManager*>(owner_data);
      owner->signal_signal_.emit(
          g_dbus_object_get_object_path(G_DBUS_OBJECT(object)), g_dbus_proxy_get_interface_name(interface), name,
          parameters
      );
    };
    self->handlers_.push_back(g_signal_connect(manager, "interface-proxy-signal", G_CALLBACK(signal), self));

    self->signal_changed_.emit();
  }

  bool ObjectManager::owned() const {
    if (manager_ == nullptr) {
      return false;
    }
    gchar* owner = g_dbus_object_manager_client_get_name_owner(G_DBUS_OBJECT_MANAGER_CLIENT(manager_));
    const bool owned = owner != nullptr;
    g_free(owner);
    return owned;
  }

  std::vector<std::string> ObjectManager::paths_with(const char* interface) const {
    std::vector<std::string> paths;
    if (manager_ == nullptr) {
      return paths;
    }
    GList* objects = g_dbus_object_manager_get_objects(manager_);
    for (GList* item = objects; item != nullptr; item = item->next) {
      auto* object = G_DBUS_OBJECT(item->data);
      if (GDBusInterface* found = g_dbus_object_get_interface(object, interface)) {
        paths.emplace_back(g_dbus_object_get_object_path(object));
        g_object_unref(found);
      }
    }
    g_list_free_full(objects, g_object_unref);
    return paths;
  }

  GDBusProxy* ObjectManager::interface(const std::string& path, const char* interface) const {
    if (manager_ == nullptr) {
      return nullptr;
    }
    GDBusInterface* found = g_dbus_object_manager_get_interface(manager_, path.c_str(), interface);
    if (found == nullptr) {
      return nullptr;
    }
    // The manager keeps its own reference for as long as the object exists.
    g_object_unref(found);
    return G_DBUS_PROXY(found);
  }

  GDBusConnection* ObjectManager::connection() const {
    return manager_ != nullptr ? g_dbus_object_manager_client_get_connection(G_DBUS_OBJECT_MANAGER_CLIENT(manager_))
                               : nullptr;
  }

} // namespace shelly::dbus
