#pragma once

#include <cstdint>
#include <functional>
#include <gio/gio.h>
#include <memory>
#include <optional>
#include <sigc++/signal.h>
#include <string>
#include <string_view>
#include <vector>

// A thin layer over GDBus for the services that talk to system daemons: UPower,
// power-profiles-daemon, NetworkManager, BlueZ, logind (§3.1).
//
//   - Everything is asynchronous on the main loop (NFR-01). Nothing here blocks.
//   - A service may go away and come back at any time (ARCH-13, NFR-04). Proxies and
//     object managers follow the name's owner: while it is gone their state is empty,
//     and it is reloaded when the name is owned again.
//   - A reply that arrives after its owner was destroyed is dropped: every object here
//     cancels its outstanding calls in its destructor.
namespace shelly::dbus {

  // An owned reference to a GVariant.
  struct VariantUnref {
    void operator()(GVariant* value) const {
      if (value != nullptr) {
        g_variant_unref(value);
      }
    }
  };
  using Variant = std::unique_ptr<GVariant, VariantUnref>;

  // Takes ownership of `value`, sinking a floating reference.
  [[nodiscard]] Variant own(GVariant* value);
  // Adds a reference to `value`, which stays owned by its caller.
  [[nodiscard]] Variant share(GVariant* value);

  // Reading values, tolerant of the wrong type: the fallback comes back instead.
  [[nodiscard]] bool as_bool(GVariant* value, bool fallback = false);
  [[nodiscard]] double as_double(GVariant* value, double fallback = 0.0);
  [[nodiscard]] std::int64_t as_int(GVariant* value, std::int64_t fallback = 0);   // Any integer type.
  [[nodiscard]] std::string as_string(GVariant* value, std::string fallback = {}); // s, o or g.
  [[nodiscard]] std::vector<std::string> as_strings(GVariant* value);              // as or ao.
  [[nodiscard]] std::string as_bytes_string(GVariant* value);                      // ay, as text (an SSID).

  // A value from an a{sv} dictionary; null when absent.
  [[nodiscard]] Variant lookup(GVariant* dictionary, const char* key);

  // Owns a GCancellable and cancels it when destroyed. Calls made with it never report
  // back once their owner is gone.
  class Lifetime {
  public:
    Lifetime();
    ~Lifetime();
    Lifetime(const Lifetime&) = delete;
    Lifetime& operator=(const Lifetime&) = delete;

    [[nodiscard]] GCancellable* cancellable() const { return cancellable_; }

  private:
    GCancellable* cancellable_;
  };

  // What a method call reports. `reply` is the out-arguments tuple; null on error.
  struct Reply {
    Variant reply;
    std::string error;      // Empty on success.
    std::string error_name; // The D-Bus error name, when the peer sent one.
    bool timed_out = false;

    [[nodiscard]] bool ok() const { return error.empty(); }
  };
  using ReplyHandler = std::function<void(Reply)>;

  // An asynchronous method call. `parameters` may be floating; it is consumed. `done`
  // runs on the main loop, and never once `lifetime` has been destroyed. `timeout_ms`
  // of -1 is GDBus's default (25 s).
  void call(
      GDBusConnection* connection, const char* bus_name, const char* object_path, const char* interface,
      const char* method, GVariant* parameters, const Lifetime& lifetime, ReplyHandler done = {}, int timeout_ms = -1
  );

  // Sets a property through org.freedesktop.DBus.Properties.Set.
  void set_property(
      GDBusConnection* connection, const char* bus_name, const char* object_path, const char* interface,
      const char* property, GVariant* value, const Lifetime& lifetime, ReplyHandler done = {}
  );

  // A proxy for one interface of one object of a well-known name, with its properties
  // cached. Created asynchronously; never starts the service (NFR-04: a missing peer is
  // a normal state; UPowerService asks the bus itself, D264). It follows the name's owner: owned() turns false while the service
  // is gone, and the properties reload when it returns (ARCH-13).
  class Proxy {
  public:
    Proxy(GBusType bus, std::string name, std::string object_path, std::string interface);
    ~Proxy();
    Proxy(const Proxy&) = delete;
    Proxy& operator=(const Proxy&) = delete;

    // The proxy exists (creation finished) and its name has an owner.
    [[nodiscard]] bool owned() const;

    // A cached property; null when unknown.
    [[nodiscard]] Variant property(const char* name) const;
    [[nodiscard]] bool get_bool(const char* name, bool fallback = false) const;
    [[nodiscard]] double get_double(const char* name, double fallback = 0.0) const;
    [[nodiscard]] std::int64_t get_int(const char* name, std::int64_t fallback = 0) const;
    [[nodiscard]] std::string get_string(const char* name, std::string fallback = {}) const;
    [[nodiscard]] std::vector<std::string> get_strings(const char* name) const;

    void call(const char* method, GVariant* parameters, ReplyHandler done = {}, int timeout_ms = -1);
    void set(const char* property, GVariant* value, ReplyHandler done = {});

    [[nodiscard]] GDBusConnection* connection() const;
    [[nodiscard]] const std::string& name() const { return name_; }
    [[nodiscard]] const std::string& object_path() const { return object_path_; }

    // owned() changed, or the properties were reloaded wholesale.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }
    // Some properties changed; the names of the changed and invalidated ones.
    [[nodiscard]] sigc::signal<void(const std::vector<std::string>&)>& signal_properties() {
      return signal_properties_;
    }
    // A signal of this interface: its name and its parameters tuple.
    [[nodiscard]] sigc::signal<void(const std::string&, GVariant*)>& signal_signal() { return signal_signal_; }

  private:
    struct Creation {
      Proxy* self;
      std::weak_ptr<bool> alive;
    };

    static void on_created(GObject* source, GAsyncResult* result, gpointer data);
    static void on_properties_changed(GDBusProxy*, GVariant* changed, GStrv invalidated, gpointer data);
    static void on_signal(GDBusProxy*, const gchar* sender, const gchar* signal, GVariant* parameters, gpointer data);
    static void on_owner(GObject*, GParamSpec*, gpointer data);

    std::string name_;
    std::string object_path_;
    std::string interface_;
    GDBusProxy* proxy_ = nullptr;
    Lifetime lifetime_;
    std::shared_ptr<bool> alive_;
    sigc::signal<void()> signal_changed_;
    sigc::signal<void(const std::vector<std::string>&)> signal_properties_;
    sigc::signal<void(const std::string&, GVariant*)> signal_signal_;
  };

  // A client of a service's org.freedesktop.DBus.ObjectManager: every object under a
  // path, with a cached proxy for each of its interfaces. BlueZ and NetworkManager are
  // read this way. It follows the name's owner: when the service goes, every object is
  // removed; when it comes back, they are added again (ARCH-13).
  class ObjectManager {
  public:
    ObjectManager(GBusType bus, std::string name, std::string path);
    ~ObjectManager();
    ObjectManager(const ObjectManager&) = delete;
    ObjectManager& operator=(const ObjectManager&) = delete;

    // The manager exists and the name has an owner.
    [[nodiscard]] bool owned() const;

    // Object paths that implement `interface`, in no particular order.
    [[nodiscard]] std::vector<std::string> paths_with(const char* interface) const;
    // The interface proxy of an object, or null. Borrowed: valid until the object goes.
    [[nodiscard]] GDBusProxy* interface(const std::string& path, const char* interface) const;

    [[nodiscard]] GDBusConnection* connection() const;
    [[nodiscard]] const std::string& name() const { return name_; }

    // owned() changed, or objects were added or removed.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }
    // Properties of one object's interface changed: path, interface, changed names.
    [[nodiscard]] sigc::signal<void(const std::string&, const std::string&, const std::vector<std::string>&)>&
    signal_properties() {
      return signal_properties_;
    }
    // A signal from one object's interface: path, interface, signal name, parameters.
    [[nodiscard]] sigc::signal<void(const std::string&, const std::string&, const std::string&, GVariant*)>&
    signal_signal() {
      return signal_signal_;
    }

  private:
    struct Creation {
      ObjectManager* self;
      std::weak_ptr<bool> alive;
    };

    static void on_created(GObject* source, GAsyncResult* result, gpointer data);

    std::string name_;
    std::string path_;
    GDBusObjectManager* manager_ = nullptr;
    std::vector<gulong> handlers_;
    Lifetime lifetime_;
    std::shared_ptr<bool> alive_;
    sigc::signal<void()> signal_changed_;
    sigc::signal<void(const std::string&, const std::string&, const std::vector<std::string>&)> signal_properties_;
    sigc::signal<void(const std::string&, const std::string&, const std::string&, GVariant*)> signal_signal_;
  };

  // Property names out of an org.freedesktop.DBus.Properties.PropertiesChanged pair.
  [[nodiscard]] std::vector<std::string> changed_names(GVariant* changed, const gchar* const* invalidated);

} // namespace shelly::dbus
