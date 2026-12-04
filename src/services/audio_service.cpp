// The audio service: ported from the reference's src/pipewire/pipewire_service.cpp and
// src/pipewire/wireplumber_mixer.cpp. Copyright (c) 2026 noctalia-dev, MIT licence
// (THIRD_PARTY_NOTICES.md). Reduced to WirePlumber's client library (D127).

#include "services/audio_service.hpp"

#include "core/audio.hpp"
#include "core/log.hpp"
#include "services/wireplumber.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <giomm/file.h>
#include <glibmm/main.h>
#include <optional>
#include <spa/param/route.h>
#include <spa/pod/parser.h>
#include <string_view>
#include <wp/wp.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"audio"};

    constexpr unsigned int kReconnectInitialMs = 250;
    constexpr unsigned int kReconnectMaxMs = 5000;
    constexpr guint kInvalidId = 0xffffffffU; // SPA_ID_INVALID
    constexpr int kScaleCubic = 1;            // wp_mixer_api_volume_scale: SCALE_CUBIC
    // A level change smaller than this is not worth a write (the reference's epsilon).
    constexpr double kLevelEpsilon = 0.0001;

    // Where PipeWire's socket appears: $PIPEWIRE_REMOTE (default "pipewire-0") in
    // $PIPEWIRE_RUNTIME_DIR, else $XDG_RUNTIME_DIR, as libpipewire looks for it. Empty when
    // neither directory is known.
    std::filesystem::path pipewire_socket() {
      const char* remote = std::getenv("PIPEWIRE_REMOTE");
      std::filesystem::path name = remote != nullptr && remote[0] != '\0' ? remote : "pipewire-0";
      if (name.is_absolute()) {
        return name;
      }
      for (const char* variable : {"PIPEWIRE_RUNTIME_DIR", "XDG_RUNTIME_DIR"}) {
        const char* directory = std::getenv(variable);
        if (directory != nullptr && directory[0] != '\0') {
          return std::filesystem::path{directory} / name;
        }
      }
      return {};
    }

    std::string property_of(WpPipewireObject* object, const char* key) {
      const gchar* value = wp_pipewire_object_get_property(object, key);
      return value != nullptr ? value : "";
    }

    // The port.type and name of a device's active output route, from the Route params
    // WirePlumber keeps for it. `profile_device` is the sink's card.profile.device, which
    // tells the routes of a card's several outputs apart; without one any output will do.
    struct Route {
      std::string port_type;
      std::string name;
    };

    std::optional<Route> output_route(WpPipewireObject* device, std::optional<int> profile_device) {
      WpIterator* routes = wp_pipewire_object_enum_params_sync(device, "Route", nullptr);
      if (routes == nullptr) {
        return std::nullopt;
      }
      std::optional<Route> found;
      GValue item = G_VALUE_INIT;
      while (!found && wp_iterator_next(routes, &item) != FALSE) {
        const spa_pod* pod = wp_spa_pod_get_spa_pod(static_cast<WpSpaPod*>(g_value_get_boxed(&item)));
        spa_pod_parser parser;
        spa_pod_parser_pod(&parser, pod);
        spa_pod_frame frame;
        std::uint32_t direction = 0;
        std::int32_t index = -1;
        const char* name = nullptr;
        const spa_pod* info = nullptr;
        if (spa_pod_parser_push_object(&parser, &frame, SPA_TYPE_OBJECT_ParamRoute, nullptr) == 0) {
          const int parsed = spa_pod_parser_get(
              &parser, SPA_PARAM_ROUTE_direction, SPA_POD_Id(&direction), SPA_PARAM_ROUTE_device, SPA_POD_Int(&index),
              SPA_PARAM_ROUTE_name, SPA_POD_String(&name), SPA_PARAM_ROUTE_info, SPA_POD_OPT_Pod(&info), 0
          );
          spa_pod_parser_pop(&parser, &frame);
          if (parsed >= 0 && direction == SPA_DIRECTION_OUTPUT && (!profile_device || index == *profile_device)) {
            Route route;
            route.name = name != nullptr ? name : "";
            // info: Struct(Int n, then n pairs of String key, String value).
            spa_pod_parser pairs;
            spa_pod_frame pairs_frame;
            std::int32_t count = 0;
            if (info != nullptr) {
              spa_pod_parser_pod(&pairs, info);
              if (spa_pod_parser_push_struct(&pairs, &pairs_frame) == 0) {
                if (spa_pod_parser_get_int(&pairs, &count) == 0) {
                  for (std::int32_t i = 0; i < count; ++i) {
                    const char* key = nullptr;
                    const char* value = nullptr;
                    if (spa_pod_parser_get_string(&pairs, &key) < 0 || spa_pod_parser_get_string(&pairs, &value) < 0) {
                      break;
                    }
                    if (key != nullptr && value != nullptr && std::string_view{key} == "port.type") {
                      route.port_type = value;
                    }
                  }
                }
                spa_pod_parser_pop(&pairs, &pairs_frame);
              }
            }
            found = std::move(route);
          }
        }
        g_value_unset(&item);
      }
      wp_iterator_unref(routes);
      return found;
    }

    void emit_mixer_write(WpPlugin* mixer, guint id, const char* key, GVariant* value) {
      GVariantBuilder builder;
      g_variant_builder_init(&builder, G_VARIANT_TYPE_VARDICT);
      g_variant_builder_add(&builder, "{sv}", key, value);
      GVariant* variant = g_variant_ref_sink(g_variant_builder_end(&builder));
      gboolean ok = FALSE;
      g_signal_emit_by_name(mixer, "set-volume", id, variant, &ok);
      g_variant_unref(variant);
      if (ok == FALSE) {
        kLog.debug("mixer-api refused to set {} on node {}", key, id);
      }
    }

  } // namespace

  // What an asynchronous WirePlumber completion needs to find its way back, or to notice
  // that the service, or the connection it was started on, is gone.
  struct AudioService::Pending {
    AudioService* self;
    std::weak_ptr<bool> alive;
    unsigned int generation;
    bool mixer; // Which module: mixer-api or default-nodes-api.
  };

  AudioService::AudioService() : reconnect_delay_ms_(kReconnectInitialMs), alive_(std::make_shared<bool>(true)) {
    ensure_wireplumber();
    connect();
  }

  AudioService::~AudioService() {
    reconnect_.disconnect();
    alive_.reset();
    disconnect(false);
  }

  void AudioService::connect() {
    // module.rt off, as in the reference: a realtime portal that reports a limit of 0
    // would otherwise get the shell killed (docs/parity/audio.md, "Objects and keys").
    core_ =
        wp_core_new(nullptr, nullptr, wp_properties_new("module.rt", "false", "application.name", "Shelly", nullptr));
    if (core_ == nullptr) {
      schedule_reconnect();
      return;
    }
    const auto on_disconnected = +[](WpCore*, gpointer data) {
      auto* self = static_cast<AudioService*>(data);
      // Not from inside the core's own signal: tear down on the next turn of the loop.
      std::weak_ptr<bool> alive = self->alive_;
      const unsigned int generation = self->generation_;
      Glib::signal_idle().connect_once([self, alive, generation] {
        if (!alive.expired() && self->generation_ == generation) {
          kLog.info("PipeWire went away; reconnecting");
          self->disconnect(true);
        }
      });
    };
    handlers_.emplace_back(core_, g_signal_connect(core_, "disconnected", G_CALLBACK(on_disconnected), this));

    if (wp_core_connect(core_) == FALSE) {
      if (!absence_logged_) {
        absence_logged_ = true; // NFR-07: once per absence, not on every attempt.
        kLog.debug("PipeWire is not running; trying again");
      }
      disconnect(true);
      return;
    }
    reconnect_delay_ms_ = kReconnectInitialMs;
    absence_logged_ = false;
    socket_monitor_.reset();

    // The nodes, for their names. FEATURES_MINIMAL includes the info with node.description.
    nodes_ = wp_object_manager_new();
    wp_object_manager_add_interest(nodes_, WP_TYPE_NODE, nullptr);
    wp_object_manager_request_object_features(nodes_, WP_TYPE_NODE, WP_PIPEWIRE_OBJECT_FEATURES_MINIMAL);
    const auto on_nodes =
        +[](WpObjectManager*, gpointer, gpointer data) { static_cast<AudioService*>(data)->refresh(); };
    handlers_.emplace_back(nodes_, g_signal_connect(nodes_, "object-added", G_CALLBACK(on_nodes), this));
    handlers_.emplace_back(nodes_, g_signal_connect(nodes_, "object-removed", G_CALLBACK(on_nodes), this));
    wp_core_install_object_manager(core_, nodes_);

    // The devices, with their routes: a jack plugged in switches the card's route, which
    // turns the output glyph into a headset (AUD-05).
    devices_ = wp_object_manager_new();
    wp_object_manager_add_interest(devices_, WP_TYPE_DEVICE, nullptr);
    wp_object_manager_request_object_features(
        devices_, WP_TYPE_DEVICE,
        static_cast<WpObjectFeatures>(WP_PIPEWIRE_OBJECT_FEATURES_MINIMAL | WP_PIPEWIRE_OBJECT_FEATURE_PARAM_ROUTE)
    );
    const auto on_device_added = +[](WpObjectManager*, gpointer object, gpointer data) {
      auto* self = static_cast<AudioService*>(data);
      const auto on_params = +[](WpPipewireObject*, const gchar* id, gpointer watch) {
        const auto* pending = static_cast<const Pending*>(watch);
        if (!pending->alive.expired()
            && pending->self->generation_ == pending->generation
            && g_strcmp0(id, "Route") == 0) {
          pending->self->refresh();
        }
      };
      // Held as long as the device lives, which may outlast the service or its connection:
      // the watch checks both before it reaches back.
      g_signal_connect_data(
          object, "params-changed", G_CALLBACK(on_params), new Pending{self, self->alive_, self->generation_, false},
          +[](gpointer watch, GClosure*) { delete static_cast<Pending*>(watch); }, GConnectFlags{}
      );
      self->refresh();
    };
    handlers_.emplace_back(devices_, g_signal_connect(devices_, "object-added", G_CALLBACK(on_device_added), this));
    handlers_.emplace_back(devices_, g_signal_connect(devices_, "object-removed", G_CALLBACK(on_nodes), this));
    wp_core_install_object_manager(core_, devices_);

    const auto on_loaded = +[](GObject* source, GAsyncResult* result, gpointer data) {
      std::unique_ptr<Pending> pending{static_cast<Pending*>(data)};
      GError* error = nullptr;
      const bool ok = wp_core_load_component_finish(WP_CORE(source), result, &error) != FALSE;
      if (!ok) {
        kLog.warning(
            "cannot load WirePlumber's {}: {}", pending->mixer ? "mixer-api" : "default-nodes-api",
            error != nullptr ? error->message : "unknown error"
        );
      }
      g_clear_error(&error);
      if (pending->alive.expired() || pending->self->generation_ != pending->generation) {
        return;
      }
      pending->self->on_component_loaded(pending->mixer, ok);
    };
    wp_core_load_component(
        core_, "libwireplumber-module-mixer-api", "module", nullptr, nullptr, nullptr, on_loaded,
        new Pending{this, alive_, generation_, true}
    );
    wp_core_load_component(
        core_, "libwireplumber-module-default-nodes-api", "module", nullptr, nullptr, nullptr, on_loaded,
        new Pending{this, alive_, generation_, false}
    );
  }

  void AudioService::on_component_loaded(bool mixer, bool ok) {
    if (!ok) {
      return; // Logged; stays unavailable until the next reconnect.
    }
    WpPlugin* plugin = wp_plugin_find(core_, mixer ? "mixer-api" : "default-nodes-api");
    if (plugin == nullptr) {
      kLog.warning_once("plugin", "a WirePlumber module loaded but its plugin is missing");
      return;
    }
    (mixer ? mixer_ : defaults_) = plugin;
    const auto on_activated = +[](GObject* source, GAsyncResult* result, gpointer data) {
      std::unique_ptr<Pending> pending{static_cast<Pending*>(data)};
      GError* error = nullptr;
      const bool activated = wp_object_activate_finish(WP_OBJECT(source), result, &error) != FALSE;
      if (!activated) {
        kLog.warning("cannot activate a WirePlumber plugin: {}", error != nullptr ? error->message : "unknown error");
      }
      g_clear_error(&error);
      if (pending->alive.expired() || pending->self->generation_ != pending->generation) {
        return;
      }
      pending->self->on_plugin_activated(pending->mixer, activated);
    };
    wp_object_activate(
        WP_OBJECT(plugin), WP_PLUGIN_FEATURE_ENABLED, nullptr, on_activated,
        new Pending{this, alive_, generation_, mixer}
    );
  }

  void AudioService::on_plugin_activated(bool mixer, bool ok) {
    if (!ok) {
      return;
    }
    if (mixer) {
      // The perceptual scale the reference shows and writes (its default is linear).
      g_object_set(mixer_, "scale", kScaleCubic, nullptr);
      const auto on_mixer = +[](WpPlugin*, guint, gpointer data) { static_cast<AudioService*>(data)->refresh(); };
      handlers_.emplace_back(mixer_, g_signal_connect(mixer_, "changed", G_CALLBACK(on_mixer), this));
      mixer_ready_ = true;
    } else {
      const auto on_defaults = +[](WpPlugin*, gpointer data) { static_cast<AudioService*>(data)->refresh(); };
      handlers_.emplace_back(defaults_, g_signal_connect(defaults_, "changed", G_CALLBACK(on_defaults), this));
      defaults_ready_ = true;
    }
    if (mixer_ready_ && defaults_ready_) {
      kLog.debug("connected to PipeWire through WirePlumber");
      ready_ = true;
      refresh();
      signal_changed_.emit();
    }
  }

  void AudioService::disconnect(bool reconnect) {
    ++generation_;
    for (const auto& [instance, handler] : handlers_) {
      g_signal_handler_disconnect(instance, handler);
    }
    handlers_.clear();
    g_clear_object(&mixer_);
    g_clear_object(&defaults_);
    g_clear_object(&nodes_);
    g_clear_object(&devices_);
    if (core_ != nullptr) {
      if (wp_core_is_connected(core_) != FALSE) {
        wp_core_disconnect(core_);
      }
      g_clear_object(&core_);
    }
    const bool was_shown = ready_;
    mixer_ready_ = false;
    defaults_ready_ = false;
    ready_ = false;
    output_ = {};
    input_ = {};
    if (reconnect) {
      schedule_reconnect();
    }
    if (was_shown && alive_) {
      signal_changed_.emit();
    }
  }

  void AudioService::schedule_reconnect() {
    reconnect_.disconnect();
    // NFR-02: once the retries have slowed to their longest interval, stop waking up and
    // wait for the socket to appear instead.
    if (reconnect_delay_ms_ >= kReconnectMaxMs && watch_for_socket()) {
      return;
    }
    const unsigned int delay = reconnect_delay_ms_;
    reconnect_delay_ms_ = std::min(reconnect_delay_ms_ * 2, kReconnectMaxMs);
    reconnect_ = Glib::signal_timeout().connect(
        [this] {
          if (core_ != nullptr) {
            disconnect(false);
          }
          connect();
          return false;
        },
        delay
    );
  }

  bool AudioService::watch_for_socket() {
    if (socket_monitor_) {
      return true;
    }
    const std::filesystem::path socket = pipewire_socket();
    if (socket.empty()) {
      return false;
    }
    try {
      socket_monitor_ = Gio::File::create_for_path(socket.parent_path().string())->monitor_directory();
    } catch (const Glib::Error& error) {
      kLog.debug("cannot watch {} for PipeWire: {}", socket.parent_path().string(), error.what());
      return false;
    }
    const std::string name = socket.filename().string();
    socket_monitor_->signal_changed().connect([this, name, alive = std::weak_ptr<bool>{alive_}](
                                                  const Glib::RefPtr<Gio::File>& file, const Glib::RefPtr<Gio::File>&,
                                                  Gio::FileMonitor::Event event
                                              ) {
      if (event != Gio::FileMonitor::Event::CREATED || !file || file->get_basename() != name) {
        return;
      }
      // Not from inside the monitor's own signal; and the socket may only just be
      // listening, so the first attempt waits the shortest delay.
      Glib::signal_idle().connect_once([this, alive] {
        if (alive.expired() || core_ != nullptr) {
          return;
        }
        kLog.debug("PipeWire's socket appeared");
        socket_monitor_.reset();
        reconnect_delay_ms_ = kReconnectInitialMs;
        schedule_reconnect();
      });
    });
    kLog.debug("waiting for PipeWire's socket {}", socket.string());
    return true;
  }

  AudioDevice AudioService::read_default(const char* media_class) const {
    AudioDevice device;
    guint id = kInvalidId;
    g_signal_emit_by_name(defaults_, "get-default-node", media_class, &id);
    if (id == kInvalidId) {
      return device;
    }
    auto* node = static_cast<WpPipewireObject*>(wp_object_manager_lookup(
        nodes_, WP_TYPE_NODE, WP_CONSTRAINT_TYPE_PW_GLOBAL_PROPERTY, "object.id", "=u", id, nullptr
    ));
    if (node == nullptr) {
      return device;
    }
    device.id = id;
    device.label = audio::device_label(
        property_of(node, "node.description"), property_of(node, "node.nick"), property_of(node, "node.name")
    );
    if (std::string_view{media_class} == "Audio/Sink") {
      device.headphones = plays_on_headphones(node);
    }
    g_object_unref(node);

    // The level is unknown until the mixer has it: no made-up 100 % meanwhile.
    GVariant* volume = nullptr;
    g_signal_emit_by_name(mixer_, "get-volume", id, &volume);
    if (volume == nullptr) {
      return device;
    }
    gdouble level = 0.0;
    gboolean muted = FALSE;
    const bool has_level = g_variant_lookup(volume, "volume", "d", &level) != FALSE;
    g_variant_lookup(volume, "mute", "b", &muted);
    g_variant_unref(volume);
    if (!has_level) {
      return device;
    }
    device.present = true;
    device.level = std::max(0.0, level);
    device.muted = muted != FALSE;
    return device;
  }

  bool AudioService::plays_on_headphones(WpPipewireObject* node) const {
    const std::string device_id = property_of(node, "device.id");
    if (device_id.empty()) {
      return false; // A virtual sink (a filter, a loopback) has no device behind it.
    }
    auto* device = static_cast<WpPipewireObject*>(wp_object_manager_lookup(
        devices_, WP_TYPE_DEVICE, WP_CONSTRAINT_TYPE_PW_GLOBAL_PROPERTY, "object.id", "=s", device_id.c_str(), nullptr
    ));
    if (device == nullptr) {
      return false;
    }
    std::optional<int> profile_device;
    const std::string profile = property_of(node, "card.profile.device");
    int index = 0;
    if (const auto [end, error] = std::from_chars(profile.data(), profile.data() + profile.size(), index);
        error == std::errc{} && end == profile.data() + profile.size() && !profile.empty()) {
      profile_device = index;
    }
    const std::optional<Route> route = output_route(device, profile_device);
    const bool headphones = audio::is_headphones(
        property_of(device, "device.form-factor"), route ? route->port_type : "", route ? route->name : ""
    );
    g_object_unref(device);
    return headphones;
  }

  void AudioService::refresh() {
    if (!ready_) {
      return;
    }
    AudioDevice output = read_default("Audio/Sink");
    AudioDevice input = read_default("Audio/Source");
    if (output == output_ && input == input_) {
      return;
    }
    output_ = std::move(output);
    input_ = std::move(input);
    signal_changed_.emit();
  }

  void AudioService::set_level(Direction direction, double level) {
    AudioDevice& device = direction == Direction::Output ? output_ : input_;
    if (!ready_ || !device.present) {
      return;
    }
    level = std::clamp(level, 0.0, 1.0); // AUD-02: never above 100 % from Shelly.
    if (std::abs(device.level - level) < kLevelEpsilon) {
      return;
    }
    emit_mixer_write(mixer_, device.id, "volume", g_variant_new_double(level));
    device.level = level; // Optimistic; the mixer's echo confirms it.
    signal_changed_.emit();
    signal_preview_.emit(direction);
  }

  void AudioService::set_muted(Direction direction, bool muted) {
    AudioDevice& device = direction == Direction::Output ? output_ : input_;
    if (!ready_ || !device.present || device.muted == muted) {
      return;
    }
    emit_mixer_write(mixer_, device.id, "mute", g_variant_new_boolean(muted ? TRUE : FALSE));
    device.muted = muted;
    signal_changed_.emit();
    signal_preview_.emit(direction);
  }

  void AudioService::scroll_output(int steps) {
    if (steps == 0 || !ready_ || !output_.present) {
      return;
    }
    // Quick steps the same way build on the level the last one asked for, so the echo of
    // a write still on its way cannot undo the next notch. Every notch counts (DS-43).
    const std::int64_t now = g_get_monotonic_time() / 1000;
    const int direction = steps > 0 ? 1 : -1;
    const bool held = direction == scroll_direction_ && now - scroll_at_ms_ <= audio::kScrollHoldMs;
    const double base = held ? scroll_target_ : output_.level;
    const double target = audio::scroll_target(base, steps);
    scroll_direction_ = direction;
    scroll_at_ms_ = now;
    scroll_target_ = target;
    if (target != base) {
      set_level(Direction::Output, target);
    }
  }

} // namespace shelly::services
