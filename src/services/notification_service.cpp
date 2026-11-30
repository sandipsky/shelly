#include "services/notification_service.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/private_file.hpp"
#include "core/serial_worker.hpp"
#include "services/app_identity.hpp"
#include "services/app_index.hpp"
#include "services/dbus.hpp"
#include "shelly_build_config.hpp"

#include <algorithm>
#include <format>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glibmm/main.h>
#include <map>
#include <sys/stat.h>

namespace shelly::services {

  namespace {

    namespace fs = std::filesystem;
    using notifications::Image;

    constexpr log::Domain kLog{"notifications"};

    constexpr const char* kBusName = "org.freedesktop.Notifications";
    constexpr const char* kObjectPath = "/org/freedesktop/Notifications";
    constexpr const char* kInterface = "org.freedesktop.Notifications";

    // Pictures are kept this large at most: a toast's slot is 40 px, up to 2.5 times that
    // at the largest toast size, on a display scaled twice (docs/parity/notifications.md,
    // point 5). The history file keeps them at the reference's 96 px.
    constexpr int kMemoryImageSide = 256;
    constexpr int kStoredImageSide = 96;
    // A picture file larger than this is not read.
    constexpr std::size_t kMaxImageFileBytes = 32U * 1024U * 1024U;
    constexpr std::size_t kMaxHistoryFileBytes = 16U * 1024U * 1024U;
    constexpr unsigned int kRetentionCheckSeconds = 60;
    constexpr unsigned int kSaveDelayMs = 250;

    constexpr const char* kHistoryFile = "notification_history.json";
    constexpr const char* kAssetsDir = "notification_history_assets";

    constexpr const char* kIntrospection = R"(<node>
  <interface name="org.freedesktop.Notifications">
    <method name="Notify">
      <arg type="s" name="app_name" direction="in"/>
      <arg type="u" name="replaces_id" direction="in"/>
      <arg type="s" name="app_icon" direction="in"/>
      <arg type="s" name="summary" direction="in"/>
      <arg type="s" name="body" direction="in"/>
      <arg type="as" name="actions" direction="in"/>
      <arg type="a{sv}" name="hints" direction="in"/>
      <arg type="i" name="expire_timeout" direction="in"/>
      <arg type="u" name="id" direction="out"/>
    </method>
    <method name="CloseNotification">
      <arg type="u" name="id" direction="in"/>
    </method>
    <method name="GetCapabilities">
      <arg type="as" name="capabilities" direction="out"/>
    </method>
    <method name="GetServerInformation">
      <arg type="s" name="name" direction="out"/>
      <arg type="s" name="vendor" direction="out"/>
      <arg type="s" name="version" direction="out"/>
      <arg type="s" name="spec_version" direction="out"/>
    </method>
    <method name="InvokeAction">
      <arg type="u" name="id" direction="in"/>
      <arg type="s" name="action_key" direction="in"/>
    </method>
    <signal name="NotificationClosed">
      <arg type="u" name="id"/>
      <arg type="u" name="reason"/>
    </signal>
    <signal name="ActionInvoked">
      <arg type="u" name="id"/>
      <arg type="s" name="action_key"/>
    </signal>
    <signal name="ActivationToken">
      <arg type="u" name="id"/>
      <arg type="s" name="activation_token"/>
    </signal>
    <signal name="NotificationReplied">
      <arg type="u" name="id"/>
      <arg type="s" name="text"/>
    </signal>
  </interface>
</node>)";

    // ---- Images (worker thread) --------------------------------------------------------------

    struct PixbufUnref {
      void operator()(GdkPixbuf* pixbuf) const {
        if (pixbuf != nullptr) {
          g_object_unref(pixbuf);
        }
      }
    };
    using Pixbuf = std::unique_ptr<GdkPixbuf, PixbufUnref>;

    // At most `side` on its longer side, RGBA, rows packed.
    std::optional<Image> image_from_pixbuf(GdkPixbuf* source, int side) {
      if (source == nullptr) {
        return std::nullopt;
      }
      Pixbuf oriented{gdk_pixbuf_apply_embedded_orientation(source)};
      GdkPixbuf* pixbuf = oriented ? oriented.get() : source;
      int width = gdk_pixbuf_get_width(pixbuf);
      int height = gdk_pixbuf_get_height(pixbuf);
      if (width <= 0 || height <= 0) {
        return std::nullopt;
      }
      Pixbuf scaled;
      if (width > side || height > side) {
        const double factor = static_cast<double>(side) / std::max(width, height);
        width = std::max(1, static_cast<int>(width * factor));
        height = std::max(1, static_cast<int>(height * factor));
        scaled.reset(gdk_pixbuf_scale_simple(pixbuf, width, height, GDK_INTERP_BILINEAR));
        if (!scaled) {
          return std::nullopt;
        }
        pixbuf = scaled.get();
      }
      Pixbuf with_alpha;
      if (gdk_pixbuf_get_has_alpha(pixbuf) == 0) {
        with_alpha.reset(gdk_pixbuf_add_alpha(pixbuf, FALSE, 0, 0, 0));
        if (!with_alpha) {
          return std::nullopt;
        }
        pixbuf = with_alpha.get();
      }
      if (gdk_pixbuf_get_n_channels(pixbuf) != 4 || gdk_pixbuf_get_bits_per_sample(pixbuf) != 8) {
        return std::nullopt;
      }
      const int stride = gdk_pixbuf_get_rowstride(pixbuf);
      const guint8* pixels = gdk_pixbuf_read_pixels(pixbuf);
      Image image;
      image.width = width;
      image.height = height;
      image.row_stride = width * 4;
      image.has_alpha = true;
      image.channels = 4;
      image.bits_per_sample = 8;
      image.data.resize(static_cast<std::size_t>(image.row_stride) * static_cast<std::size_t>(height));
      for (int row = 0; row < height; ++row) {
        std::copy_n(
            pixels + static_cast<std::ptrdiff_t>(row) * stride, image.row_stride,
            image.data.begin() + static_cast<std::ptrdiff_t>(row) * image.row_stride
        );
      }
      return image;
    }

    std::optional<Image> scale_image(const Image& image, int side) {
      if (!image.usable()) {
        return std::nullopt;
      }
      Pixbuf pixbuf{gdk_pixbuf_new_from_data(
          image.data.data(), GDK_COLORSPACE_RGB, image.has_alpha ? TRUE : FALSE, 8, image.width, image.height,
          image.row_stride, nullptr, nullptr
      )};
      return image_from_pixbuf(pixbuf.get(), side);
    }

    std::optional<Image> decode_file(const std::string& path, int side) {
      struct stat info{};
      if (::stat(path.c_str(), &info) != 0
          || !S_ISREG(info.st_mode)
          || static_cast<std::size_t>(info.st_size) > kMaxImageFileBytes) {
        return std::nullopt;
      }
      GError* error = nullptr;
      Pixbuf pixbuf{gdk_pixbuf_new_from_file(path.c_str(), &error)};
      if (error != nullptr) {
        kLog.debug("cannot read the picture {}: {}", path, error->message);
        g_error_free(error);
        return std::nullopt;
      }
      return image_from_pixbuf(pixbuf.get(), side);
    }

    // A name from the pixels themselves, so the same picture is stored once.
    std::string image_file_name(const Image& image) {
      gchar* digest = g_compute_checksum_for_data(G_CHECKSUM_SHA256, image.data.data(), image.data.size());
      std::string name = std::format("i_{}.png", std::string_view{digest}.substr(0, 32));
      g_free(digest);
      return name;
    }

    bool save_png(const Image& image, const fs::path& file) {
      const std::optional<Image> small = scale_image(image, kStoredImageSide);
      if (!small) {
        return false;
      }
      Pixbuf pixbuf{gdk_pixbuf_new_from_data(
          small->data.data(), GDK_COLORSPACE_RGB, TRUE, 8, small->width, small->height, small->row_stride, nullptr,
          nullptr
      )};
      gchar* buffer = nullptr;
      gsize size = 0;
      GError* error = nullptr;
      if (gdk_pixbuf_save_to_buffer(pixbuf.get(), &buffer, &size, "png", &error, nullptr) == 0) {
        kLog.warning_once("png", std::format("cannot encode a notification picture: {}", error->message));
        g_error_free(error);
        return false;
      }
      const bool ok = private_file::write(file, std::string_view{buffer, size});
      g_free(buffer);
      return ok;
    }

    // ---- Hints --------------------------------------------------------------------------------

    std::optional<Image> image_from_variant(GVariant* value) {
      if (value == nullptr || !g_variant_is_of_type(value, G_VARIANT_TYPE("(iiibiiay)"))) {
        return std::nullopt;
      }
      gint32 width = 0;
      gint32 height = 0;
      gint32 stride = 0;
      gboolean alpha = FALSE;
      gint32 bits = 0;
      gint32 channels = 0;
      GVariant* data = nullptr;
      g_variant_get(value, "(iiibii@ay)", &width, &height, &stride, &alpha, &bits, &channels, &data);
      gsize length = 0;
      const auto* bytes = static_cast<const guint8*>(g_variant_get_fixed_array(data, &length, 1));
      Image image;
      image.width = width;
      image.height = height;
      image.row_stride = stride;
      image.has_alpha = alpha != 0;
      image.bits_per_sample = bits;
      image.channels = channels;
      if (bytes != nullptr) {
        image.data.assign(bytes, bytes + length);
      }
      g_variant_unref(data);
      return image.usable() ? std::optional<Image>{std::move(image)} : std::nullopt;
    }

    bool is_remote(std::string_view text) { return text.starts_with("http://") || text.starts_with("https://"); }

    // A local file named by a path or a file:// URL; empty for anything else.
    std::string local_path(const std::string& text) {
      if (text.starts_with("file://")) {
        gchar* path = g_filename_from_uri(text.c_str(), nullptr, nullptr);
        std::string out = path != nullptr ? path : "";
        g_free(path);
        return out;
      }
      return text.starts_with('/') ? text : std::string{};
    }

    std::string hint_string(GVariant* hints, const char* key) {
      dbus::Variant value = dbus::lookup(hints, key);
      return value ? notifications::truncate_utf8(dbus::as_string(value.get())) : std::string{};
    }

    std::int64_t wall_now_ms() { return g_get_real_time() / 1000; }

  } // namespace

  // ---- Pending Notify calls ---------------------------------------------------------------------

  struct NotificationService::Pending {
    notifications::Request request;
    GDBusMethodInvocation* invocation = nullptr; // Null for Shelly's own.
    bool ready = false;
  };

  struct NotificationService::Decoded {
    std::optional<Image> image;
  };

  std::int64_t NotificationService::now_ms() { return g_get_monotonic_time() / 1000; }

  NotificationService::NotificationService(AppIndex& apps, std::filesystem::path state_dir)
      : apps_(apps), state_dir_(std::move(state_dir)),
        manager_(notifications::Manager::Clocks{&NotificationService::now_ms, &wall_now_ms}),
        context_(g_main_context_default()), alive_(std::make_shared<bool>(true)),
        worker_(std::make_unique<SerialWorker>()) {
    connections_.push_back(manager_.signal_closed().connect(
        [this](std::uint32_t id, notifications::CloseReason reason, const std::string& sender) {
          emit(sender, "NotificationClosed", g_variant_new("(uu)", id, static_cast<guint32>(reason)));
        }
    ));
    connections_.push_back(manager_.signal_action().connect(
        [this](std::uint32_t id, const std::string& key, const std::string& sender, notifications::Origin origin) {
          if (origin == notifications::Origin::Internal) {
            signal_internal_action_.emit(id, key);
            return;
          }
          if (!pending_token_.empty()) {
            emit(sender, "ActivationToken", g_variant_new("(us)", id, pending_token_.c_str()));
          }
          emit(sender, "ActionInvoked", g_variant_new("(us)", id, key.c_str()));
        }
    ));
    connections_.push_back(
        manager_.signal_reply().connect([this](std::uint32_t id, const std::string& text, const std::string& sender) {
          if (!pending_token_.empty()) {
            emit(sender, "ActivationToken", g_variant_new("(us)", id, pending_token_.c_str()));
          }
          if (!sender.empty()) {
            emit(sender, "NotificationReplied", g_variant_new("(us)", id, text.c_str()));
          }
        })
    );
    connections_.push_back(manager_.signal_event().connect([this](const Notification&, notifications::Event) {
      reschedule_expiry();
    }));
    connections_.push_back(manager_.signal_history_changed().connect([this] { schedule_save(); }));
    load();
  }

  NotificationService::~NotificationService() {
    // Close calls held back for history go out now, as expired (the reference's shutdown).
    manager_.flush_pending_closes();
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    expiry_timer_.disconnect();
    retention_timer_.disconnect();
    if (save_timer_.connected()) {
      save_timer_.disconnect();
      save();
    }
    for (const std::shared_ptr<Pending>& pending : pending_) {
      if (pending->invocation != nullptr) {
        g_dbus_method_invocation_return_dbus_error(
            pending->invocation, "org.freedesktop.Notifications.Error.Shutdown", "the notification daemon is stopping"
        );
      }
    }
    pending_.clear();
    unown_name();
    worker_.reset(); // Runs the last save before returning.
  }

  // ---- The bus name ------------------------------------------------------------------------------

  void NotificationService::set_daemon_enabled(bool enabled) {
    if (enabled == daemon_enabled_) {
      return;
    }
    daemon_enabled_ = enabled;
    if (enabled) {
      own_name();
    } else {
      kLog.info("notification daemon turned off");
      unown_name();
    }
  }

  void NotificationService::own_name() {
    // Allow replacement, and stay queued while another daemon has the name: GDBus hands
    // it over when that daemon leaves (docs/parity/notifications.md, point 28).
    owner_id_ = g_bus_own_name(
        G_BUS_TYPE_SESSION, kBusName, G_BUS_NAME_OWNER_FLAGS_ALLOW_REPLACEMENT, &NotificationService::on_bus_acquired,
        &NotificationService::on_name_acquired, &NotificationService::on_name_lost, this, nullptr
    );
  }

  void NotificationService::unown_name() {
    if (registration_ != 0 && connection_ != nullptr) {
      g_dbus_connection_unregister_object(connection_, registration_);
    }
    registration_ = 0;
    if (owner_id_ != 0) {
      g_bus_unown_name(owner_id_);
      owner_id_ = 0;
    }
    if (connection_ != nullptr) {
      g_object_unref(connection_);
      connection_ = nullptr;
    }
    owns_name_ = false;
    loss_announced_ = false;
  }

  void NotificationService::on_bus_acquired(GDBusConnection* connection, const gchar*, gpointer data) {
    auto* self = static_cast<NotificationService*>(data);
    static GDBusNodeInfo* info = g_dbus_node_info_new_for_xml(kIntrospection, nullptr);
    static const GDBusInterfaceVTable kVTable = {&NotificationService::on_method_call, nullptr, nullptr, {}};
    if (self->connection_ == nullptr) {
      self->connection_ = G_DBUS_CONNECTION(g_object_ref(connection));
    }
    GError* error = nullptr;
    self->registration_ = g_dbus_connection_register_object(
        connection, kObjectPath, info->interfaces[0], &kVTable, self, nullptr, &error
    );
    if (self->registration_ == 0) {
      kLog.error("cannot export the notification daemon: {}", error != nullptr ? error->message : "unknown error");
      g_clear_error(&error);
    }
  }

  void NotificationService::on_name_acquired(GDBusConnection*, const gchar*, gpointer data) {
    auto* self = static_cast<NotificationService*>(data);
    self->owns_name_ = true;
    self->loss_announced_ = false;
    kLog.info("listening on org.freedesktop.Notifications");
  }

  void NotificationService::on_name_lost(GDBusConnection* connection, const gchar*, gpointer data) {
    auto* self = static_cast<NotificationService*>(data);
    self->owns_name_ = false;
    if (connection == nullptr) {
      kLog.warning_once("no-bus", "no session bus: notifications from applications cannot arrive");
      return;
    }
    if (self->loss_announced_) {
      return;
    }
    self->loss_announced_ = true;
    kLog.warning("another notification daemon owns org.freedesktop.Notifications; waiting for it to leave");
    self->notify(
        Internal{
            .app_name = "Shelly",
            .summary = "Another notification daemon is running",
            .body = "Notifications from applications go to it. Shelly takes over when it stops.",
            .urgency = notifications::Urgency::Low,
            .glyph = "bell-off",
        }
    );
  }

  void NotificationService::emit(const std::string& destination, const char* signal, GVariant* parameters) {
    g_variant_ref_sink(parameters);
    if (connection_ != nullptr && registration_ != 0) {
      GError* error = nullptr;
      // Addressed to the notification's own client: others must not act on it.
      if (g_dbus_connection_emit_signal(
              connection_, destination.empty() ? nullptr : destination.c_str(), kObjectPath, kInterface, signal,
              parameters, &error
          )
          == 0) {
        kLog.debug("cannot send {}: {}", signal, error != nullptr ? error->message : "unknown error");
        g_clear_error(&error);
      }
    }
    g_variant_unref(parameters);
  }

  // ---- Methods ----------------------------------------------------------------------------------

  void NotificationService::on_method_call(
      GDBusConnection*, const gchar* sender, const gchar*, const gchar*, const gchar* method, GVariant* parameters,
      GDBusMethodInvocation* invocation, gpointer data
  ) {
    auto* self = static_cast<NotificationService*>(data);
    const std::string_view name{method};
    if (name == "Notify") {
      self->handle_notify(sender, parameters, invocation);
      return;
    }
    if (name == "GetCapabilities") {
      const gchar* capabilities[] = {"actions", "activation-token", "body", "persistence", "inline-reply", nullptr};
      g_dbus_method_invocation_return_value(invocation, g_variant_new("(^as)", capabilities));
      return;
    }
    if (name == "GetServerInformation") {
      g_dbus_method_invocation_return_value(
          invocation, g_variant_new("(ssss)", "Shelly", "Shelly", SHELLY_VERSION, "1.2")
      );
      return;
    }
    if (name == "CloseNotification") {
      guint32 id = 0;
      g_variant_get(parameters, "(u)", &id);
      if (!self->manager_.close(id, notifications::CloseReason::ClosedByCall)) {
        g_dbus_method_invocation_return_dbus_error(
            invocation, "org.freedesktop.Notifications.Error.NotFound", "notification id was not found"
        );
        return;
      }
      self->reschedule_expiry();
      g_dbus_method_invocation_return_value(invocation, nullptr);
      return;
    }
    if (name == "InvokeAction") {
      guint32 id = 0;
      const gchar* key = nullptr;
      g_variant_get(parameters, "(u&s)", &id, &key);
      if (key == nullptr
          || *key == '\0'
          || !self->manager_.invoke_action(id, notifications::truncate_utf8(key), false)) {
        g_dbus_method_invocation_return_dbus_error(
            invocation, "org.freedesktop.Notifications.Error.InvalidAction",
            "action_key is not available for this notification"
        );
        return;
      }
      g_dbus_method_invocation_return_value(invocation, nullptr);
      return;
    }
    g_dbus_method_invocation_return_dbus_error(
        invocation, "org.freedesktop.DBus.Error.UnknownMethod", "no such method"
    );
  }

  void
  NotificationService::handle_notify(const gchar* sender, GVariant* parameters, GDBusMethodInvocation* invocation) {
    const gchar* app_name = nullptr;
    guint32 replaces_id = 0;
    const gchar* app_icon = nullptr;
    const gchar* summary = nullptr;
    const gchar* body = nullptr;
    const gchar** actions = nullptr;
    GVariant* hints = nullptr;
    gint32 expire_timeout = -1;
    g_variant_get(
        parameters, "(&su&s&s&s^a&s@a{sv}i)", &app_name, &replaces_id, &app_icon, &summary, &body, &actions, &hints,
        &expire_timeout
    );

    auto pending = std::make_shared<Pending>();
    pending->invocation = invocation;
    notifications::Request& request = pending->request;
    request.replaces_id = replaces_id;
    request.origin = notifications::Origin::External;
    request.app_name = notifications::truncate_utf8(app_name != nullptr ? app_name : "");
    request.summary = notifications::truncate_utf8(summary != nullptr ? summary : "");
    // NOT-01: the body loses its markup at the door (docs/parity/notifications.md, Daemon).
    request.body = notifications::sanitize_markup(notifications::truncate_utf8(body != nullptr ? body : ""));
    request.sender = sender != nullptr ? sender : "";
    request.timeout_ms = notifications::normalize_timeout(expire_timeout);
    std::vector<std::string> raw_actions;
    for (const gchar** action = actions; action != nullptr && *action != nullptr; ++action) {
      raw_actions.emplace_back(*action);
    }
    g_free(static_cast<gpointer>(actions));
    request.actions = notifications::sanitize_actions(raw_actions);

    if (dbus::Variant urgency = dbus::lookup(hints, "urgency")) {
      request.urgency = notifications::urgency_from_byte(dbus::as_int(urgency.get(), 1));
    }
    if (dbus::Variant transient = dbus::lookup(hints, "transient")) {
      request.transient = dbus::as_bool(transient.get(), false);
    }
    request.category = hint_string(hints, "category");
    request.desktop_entry = hint_string(hints, "desktop-entry");
    // SND-16: the specification's hint for a notification that brings its own sound, or
    // wants none.
    if (dbus::Variant silent = dbus::lookup(hints, "suppress-sound")) {
      request.suppress_sound = dbus::as_bool(silent.get(), false);
    }

    // The icon: app_icon, replaced by an image-path hint (svc.cpp:262-292).
    const std::string icon = notifications::truncate_utf8(app_icon != nullptr ? app_icon : "");
    std::string image_path = hint_string(hints, "image-path");
    if (image_path.empty()) {
      image_path = hint_string(hints, "image_path");
    }
    std::optional<Image> image;
    for (const char* key : {"image-data", "image_data", "icon_data"}) {
      if (image) {
        break;
      }
      dbus::Variant value = dbus::lookup(hints, key);
      image = image_from_variant(value.get());
    }
    const bool image_hint = image.has_value()
        || !image_path.empty()
        || dbus::lookup(hints, "image-data")
        || dbus::lookup(hints, "image_data")
        || dbus::lookup(hints, "icon_data");
    request.icon = image_path.empty() ? icon : image_path;
    request.icon_is_app_icon = !icon.empty() && !is_remote(icon) && !image_hint;
    g_variant_unref(hints);

    // Remote pictures are never fetched (REF-20, NFR-05).
    if (is_remote(request.icon)) {
      request.icon.clear();
    }
    // An app that names its desktop entry but sends no icon gets the entry's.
    if (request.icon.empty() && !image && !request.desktop_entry.empty()) {
      if (const AppEntry* entry =
              find_entry(apps_.entries(), notifications::normalize_desktop_key(request.desktop_entry));
          entry != nullptr && !entry->icon.empty()) {
        request.icon = entry->icon;
        request.icon_is_app_icon = true;
      }
    }

    // Files are read off the main loop (NFR-01): a picture path, or an icon that is a file.
    const std::string file = image ? std::string{} : local_path(request.icon);
    pending_.push_back(pending);
    if (!image && file.empty()) {
      pending->ready = true;
      pump();
      return;
    }
    if (!file.empty()) {
      request.icon.clear(); // Shown as the picture, or the default glyph when unreadable.
      request.icon_is_app_icon = false;
    }
    worker_->post([this, alive = std::weak_ptr<bool>{alive_}, context = context_, pending, image = std::move(image),
                   file] {
      std::optional<Image> decoded =
          image ? scale_image(*image, kMemoryImageSide) : decode_file(file, kMemoryImageSide);
      if (decoded) {
        decoded->file = image_file_name(*decoded);
      }
      post_to_main_context(context, [this, alive, pending, decoded = std::move(decoded)]() mutable {
        if (alive.expired()) {
          return;
        }
        pending->request.image = std::move(decoded);
        pending->ready = true;
        pump();
      });
    });
  }

  // Answers Notify calls in the order they came, each once its picture is in.
  void NotificationService::pump() {
    while (!pending_.empty() && pending_.front()->ready) {
      const std::shared_ptr<Pending> next = pending_.front();
      pending_.pop_front();
      const std::uint32_t id = manager_.add(std::move(next->request));
      if (next->invocation != nullptr) {
        g_dbus_method_invocation_return_value(next->invocation, g_variant_new("(u)", id));
      }
    }
    reschedule_expiry();
  }

  // ---- Shelly's own, and the UI's calls ------------------------------------------------------------

  std::uint32_t NotificationService::notify(Internal internal) {
    notifications::Request request;
    request.origin = notifications::Origin::Internal;
    request.replaces_id = internal.replaces_id;
    request.app_name = std::move(internal.app_name);
    request.summary = std::move(internal.summary);
    request.body = std::move(internal.body);
    request.urgency = internal.urgency;
    request.timeout_ms = notifications::normalize_timeout(internal.timeout_ms);
    request.glyph = std::move(internal.glyph);
    const std::uint32_t id = manager_.add(std::move(request));
    reschedule_expiry();
    return id;
  }

  void NotificationService::dismiss(std::uint32_t id) {
    manager_.close(id, notifications::CloseReason::Dismissed);
    reschedule_expiry();
  }

  bool NotificationService::invoke(std::uint32_t id, const std::string& key, const std::string& token) {
    pending_token_ = token;
    const bool done = manager_.invoke_action(id, key);
    pending_token_.clear();
    reschedule_expiry();
    return done;
  }

  bool NotificationService::reply(std::uint32_t id, const std::string& text, const std::string& token) {
    pending_token_ = token;
    const bool done = manager_.reply(id, text);
    pending_token_.clear();
    reschedule_expiry();
    return done;
  }

  void NotificationService::remove(std::uint32_t id) {
    if (manager_.find(id) != nullptr) {
      manager_.close(id, notifications::CloseReason::Dismissed);
    }
    manager_.remove_history(id);
    reschedule_expiry();
  }

  void NotificationService::clear_all() {
    std::vector<std::uint32_t> live;
    for (const Notification& notification : manager_.live()) {
      if (manager_.find_history(notification.id) != nullptr) {
        live.push_back(notification.id);
      }
    }
    for (const std::uint32_t id : live) {
      manager_.close(id, notifications::CloseReason::Dismissed);
    }
    manager_.clear_history();
    manager_.mark_all_seen();
    reschedule_expiry();
  }

  void NotificationService::set_dnd(bool enabled) { manager_.set_dnd(enabled); }

  void NotificationService::set_history_shown(bool shown) {
    manager_.set_history_shown(shown);
    if (shown) {
      manager_.mark_all_seen();
    }
  }

  void NotificationService::pause_expiry(std::uint32_t id) {
    manager_.pause_expiry(id);
    reschedule_expiry();
  }

  void NotificationService::resume_expiry(std::uint32_t id, std::optional<std::int64_t> remaining_ms) {
    manager_.resume_expiry(id, remaining_ms);
    reschedule_expiry();
  }

  void NotificationService::set_options(const Options& options) {
    manager_.set_keep_dismissed(options.keep_dismissed);
    manager_.set_retention_hours(options.retention_hours);
    retention_timer_.disconnect();
    if (options.retention_hours > 0) {
      retention_timer_ = Glib::signal_timeout().connect_seconds(
          [this] {
            manager_.apply_retention();
            return true;
          },
          kRetentionCheckSeconds
      );
    }
  }

  void NotificationService::set_filters(std::vector<notifications::Filter> filters) {
    manager_.set_filters(std::move(filters));
  }

  std::string NotificationService::display_name(const Notification& notification) const {
    const std::string& app = notification.app_name;
    if (app.empty()) {
      return app;
    }
    const std::vector<AppEntry>& entries = apps_.entries();
    const auto named = [&entries](std::string_view key) -> const AppEntry* {
      const AppEntry* entry = key.empty() ? nullptr : find_entry(entries, key);
      return entry != nullptr && !entry->name.empty() ? entry : nullptr;
    };
    if (!notification.desktop_entry.empty()) {
      if (const AppEntry* entry = named(notifications::normalize_desktop_key(notification.desktop_entry))) {
        return entry->name;
      }
    }
    if (const AppEntry* entry = named(app)) {
      return entry->name;
    }
    if (const std::size_t dot = app.rfind('.'); dot != std::string::npos && dot + 1 < app.size()) {
      if (const AppEntry* entry = named(std::string_view{app}.substr(dot + 1))) {
        return entry->name;
      }
    }
    if (notifications::looks_like_technical_id(app)) {
      return notifications::prettify_identifier(app);
    }
    return app;
  }

  // ---- Timers --------------------------------------------------------------------------------------

  void NotificationService::reschedule_expiry() {
    expiry_timer_.disconnect();
    const std::optional<std::int64_t> next = manager_.next_expiry_in_ms();
    if (!next) {
      return;
    }
    expiry_timer_ = Glib::signal_timeout().connect(
        [this] {
          manager_.process_expired();
          reschedule_expiry();
          return false;
        },
        static_cast<unsigned int>(std::clamp<std::int64_t>(*next, 1, 24LL * 3600 * 1000))
    );
  }

  // ---- History files (NOT-05) ----------------------------------------------------------------------

  void NotificationService::schedule_save() {
    if (save_timer_.connected()) {
      return;
    }
    save_timer_ = Glib::signal_timeout().connect(
        [this] {
          if (loaded_) {
            save();
            return false;
          }
          return true; // The stored history is still being read.
        },
        kSaveDelayMs
    );
  }

  void NotificationService::save() {
    notifications::HistoryFile file{manager_.history(), manager_.next_id(), manager_.serial()};
    // Pixels travel to the worker only for pictures not on disk yet.
    std::vector<Image> to_write;
    for (notifications::HistoryEntry& entry : file.entries) {
      if (!entry.notification.image) {
        continue;
      }
      Image& image = *entry.notification.image;
      if (!image.file.empty() && !written_images_.contains(image.file) && !image.data.empty()) {
        to_write.push_back(image);
      }
      image.data.clear();
    }
    worker_->post([alive = std::weak_ptr<bool>{alive_}, context = context_, directory = state_dir_,
                   file = std::move(file), to_write = std::move(to_write), this] {
      const fs::path assets = directory / kAssetsDir;
      std::vector<std::string> written;
      if (!to_write.empty() && private_file::ensure_directory(assets)) {
        for (const Image& image : to_write) {
          std::error_code error;
          if (fs::exists(assets / image.file, error) || save_png(image, assets / image.file)) {
            written.push_back(image.file);
          }
        }
      }
      if (!private_file::write(directory / kHistoryFile, notifications::history_to_json(file))) {
        kLog.warning_once("save", std::format("cannot write {}", (directory / kHistoryFile).string()));
      }
      // Pictures no entry names any more go.
      std::set<std::string> referenced;
      for (const notifications::HistoryEntry& entry : file.entries) {
        if (entry.notification.image) {
          referenced.insert(entry.notification.image->file);
        }
      }
      std::error_code error;
      for (const fs::directory_entry& item : fs::directory_iterator(assets, error)) {
        const std::string name = item.path().filename().string();
        if (name.starts_with("i_") && name.ends_with(".png") && !referenced.contains(name)) {
          fs::remove(item.path(), error);
        }
      }
      post_to_main_context(context, [alive, written = std::move(written), this] {
        if (!alive.expired()) {
          written_images_.insert(written.begin(), written.end());
        }
      });
    });
  }

  void NotificationService::load() {
    worker_->post([alive = std::weak_ptr<bool>{alive_}, context = context_, directory = state_dir_, this] {
      std::optional<notifications::HistoryFile> file;
      std::vector<std::string> present;
      const fs::path path = directory / kHistoryFile;
      if (const std::optional<std::string> text = private_file::read(path, kMaxHistoryFileBytes)) {
        file = notifications::history_from_json(*text);
        if (!file) {
          // Kept for the user to look at; history starts empty (as the clipboard, D157).
          std::error_code error;
          fs::rename(path, fs::path{path}.concat(".broken"), error);
          kLog.warning("{} could not be read; it was renamed {}.broken", path.string(), path.filename().string());
        }
      }
      if (file) {
        for (notifications::HistoryEntry& entry : file->entries) {
          if (!entry.notification.image) {
            continue;
          }
          const std::string name = entry.notification.image->file;
          std::optional<Image> image = decode_file((directory / kAssetsDir / name).string(), kStoredImageSide);
          if (image) {
            image->file = name;
            present.push_back(name);
          }
          entry.notification.image = std::move(image);
        }
      }
      post_to_main_context(context, [alive, file = std::move(file), present = std::move(present), this]() mutable {
        if (alive.expired()) {
          return;
        }
        loaded_ = true;
        written_images_.insert(present.begin(), present.end());
        if (file) {
          manager_.load_history(std::move(file->entries), file->next_id, file->serial);
        }
      });
    });
  }

} // namespace shelly::services
