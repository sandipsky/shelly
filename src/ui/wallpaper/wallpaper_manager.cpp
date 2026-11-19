#include "ui/wallpaper/wallpaper_manager.hpp"

#include "core/color.hpp"
#include "core/log.hpp"
#include "core/tokens.hpp"

#include <algorithm>
#include <cmath>
#include <gdkmm/display.h>
#include <gdkmm/monitor.h>
#include <gtkmm/settings.h>
#include <random>
#include <set>

namespace shelly::ui {

  namespace {

    constexpr log::Domain kLog{"wallpaper"};

    float uniform(float low, float high) {
      static std::mt19937 engine{std::random_device{}()};
      std::uniform_real_distribution<float> distribution(low, high);
      return distribution(engine);
    }

    // A colour spec (a palette role or a hex colour, NOT-02) as GL wants it.
    wallpaper_ui::GlRenderer::Color color_of(const std::string& spec) {
      const std::optional<Rgba> color = spec.starts_with('#') ? parse_hex_color(spec) : tokens::color_for_role(spec);
      const Rgba value = color.value_or(tokens::color_for_role("surface").value_or(Rgba{}));
      return {value.r / 255.0F, value.g / 255.0F, value.b / 255.0F, value.a / 255.0F};
    }

    bool animations_enabled() {
      const Glib::RefPtr<Gtk::Settings> settings = Gtk::Settings::get_default();
      return !settings || settings->property_gtk_enable_animations().get_value();
    }

    std::vector<Glib::RefPtr<Gdk::Monitor>> monitors_of(const Glib::RefPtr<Gio::ListModel>& list) {
      std::vector<Glib::RefPtr<Gdk::Monitor>> out;
      if (!list) {
        return out;
      }
      for (guint i = 0; i < list->get_n_items(); ++i) {
        auto monitor = std::dynamic_pointer_cast<Gdk::Monitor>(list->get_object(i));
        if (monitor && !monitor->get_connector().empty()) {
          out.push_back(monitor);
        }
      }
      return out;
    }

  } // namespace

  WallpaperManager::WallpaperManager(
      config::Store& config, compositor::Backend& compositor, services::WallpaperService& service
  )
      : config_(config), compositor_(compositor), service_(service) {
    if (const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default()) {
      monitors_ = display->get_monitors();
      connections_.push_back(monitors_->signal_items_changed().connect([this](guint, guint, guint) {
        follow_monitors();
        sync();
      }));
    }
    follow_monitors();
    fill_mode_ = wallpaper::fill_mode_from(config_.snapshot().get_string("wallpaper.fill_mode"))
                     .value_or(wallpaper::FillMode::Crop);

    connections_.push_back(config_.connect("wallpaper.enabled", [this] { sync(); }));
    connections_.push_back(config_.connect("backdrop.enabled", [this] { sync(); }));
    for (const char* key :
         {"wallpaper.fill_mode", "wallpaper.fill_color", "wallpaper.transition", "wallpaper.transition_duration",
          "wallpaper.edge_smoothness", "wallpaper.transition_on_startup", "backdrop.blur_intensity",
          "backdrop.tint_intensity"}) {
      connections_.push_back(config_.connect(key, [this] { restyle(); }));
    }
    connections_.push_back(config_.connect("wallpaper.sync_transitions", [this] { synced_.reset(); }));
    if (const Glib::RefPtr<Gtk::Settings> settings = Gtk::Settings::get_default()) {
      connections_.push_back(settings->property_gtk_enable_animations().signal_changed().connect([this] {
        restyle();
      }));
    }
    connections_.push_back(service_.signal_selection_changed().connect([this] { show_selection(); }));
    connections_.push_back(service_.signal_ready().connect([this] { sync(); }));
    sync();
  }

  WallpaperManager::~WallpaperManager() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    for (sigc::connection& connection : monitor_connections_) {
      connection.disconnect();
    }
    for (Surfaces* surfaces : {&backdrops_, &wallpapers_}) {
      for (auto& [connector, surface] : *surfaces) {
        surface->close();
      }
      surfaces->clear();
    }
  }

  // The outputs and their layout (span, coverage), and the service's list for per-output
  // folders and picks.
  void WallpaperManager::follow_monitors() {
    for (sigc::connection& connection : monitor_connections_) {
      connection.disconnect();
    }
    monitor_connections_.clear();
    geometry_.clear();
    std::vector<services::WallpaperService::Output> outputs;
    // A new monitor can arrive before its connector name, which keys its surfaces; and a
    // mode, scale or position change moves the slices of span and changes the size an
    // image must cover.
    for (guint i = 0; monitors_ && i < monitors_->get_n_items(); ++i) {
      if (auto monitor = std::dynamic_pointer_cast<Gdk::Monitor>(monitors_->get_object(i))) {
        for (const char* property : {"connector", "geometry", "scale"}) {
          monitor_connections_.push_back(monitor->connect_property_changed(property, [this] {
            refresh_geometry();
            sync();
          }));
        }
      }
    }
    for (const Glib::RefPtr<Gdk::Monitor>& monitor : monitors_of(monitors_)) {
      Gdk::Rectangle area;
      monitor->get_geometry(area);
      geometry_.push_back(
          wallpaper::OutputGeometry{
              monitor->get_connector().raw(), area.get_x(), area.get_y(), area.get_width(), area.get_height(),
              monitor->get_scale()
          }
      );
      outputs.push_back(
          services::WallpaperService::Output{
              monitor->get_connector().raw(),
              (monitor->get_description() + " " + monitor->get_manufacturer() + " " + monitor->get_model()).raw()
          }
      );
    }
    service_.set_outputs(std::move(outputs));
  }

  void WallpaperManager::refresh_geometry() {
    const std::vector<wallpaper::OutputGeometry> before = geometry_;
    const auto coverage_before = [&](const std::string& connector) {
      return wallpaper::texture_coverage(before, connector, fill_mode_);
    };
    std::vector<std::pair<std::string, wallpaper::Coverage>> old;
    for (const Surfaces* surfaces : {&wallpapers_, &backdrops_}) {
      for (const auto& [connector, surface] : *surfaces) {
        old.emplace_back(connector, coverage_before(connector));
      }
    }
    follow_monitors();
    if (geometry_ == before) {
      return;
    }
    for (Surfaces* surfaces : {&wallpapers_, &backdrops_}) {
      for (auto& [connector, surface] : *surfaces) {
        surface->set_span(wallpaper::compute_span(geometry_, connector));
        const auto found = std::ranges::find(old, connector, &std::pair<std::string, wallpaper::Coverage>::first);
        if (found == old.end() || found->second != coverage_for(connector)) {
          surface->reload();
        }
      }
    }
  }

  wallpaper::Coverage WallpaperManager::coverage_for(const std::string& connector) const {
    return wallpaper::texture_coverage(geometry_, connector, fill_mode_);
  }

  wallpaper_ui::Look WallpaperManager::look() const {
    const config::Snapshot& s = config_.snapshot();
    wallpaper_ui::Look look;
    look.fill_mode = wallpaper::fill_mode_from(s.get_string("wallpaper.fill_mode")).value_or(wallpaper::FillMode::Crop);
    look.fill = color_of(s.get_string("wallpaper.fill_color"));
    look.smoothness = static_cast<float>(s.get_number("wallpaper.edge_smoothness"));
    look.duration_ms = s.get_number("wallpaper.transition_duration");
    // Point 8: with GTK's animations off a change is instant; so it is with no effect chosen.
    look.animate = !wallpaper::transitions_from(s.get_list("wallpaper.transition")).empty() && animations_enabled();
    look.on_startup = s.get_bool("wallpaper.transition_on_startup");
    look.blur = static_cast<float>(s.get_number("backdrop.blur_intensity"));
    look.tint_intensity = static_cast<float>(s.get_number("backdrop.tint_intensity"));
    look.tint = color_of("surface"); // Point 16: the reference's palette.surface.
    return look;
  }

  bool WallpaperManager::backdrop_wanted() const {
    // Only niri shows a backdrop, in its overview (the reference's isSupportedForCurrentCompositor).
    return compositor_.name() == "niri" && config_.snapshot().get_bool("backdrop.enabled");
  }

  wallpaper_ui::Effect WallpaperManager::pick(float aspect_ratio) {
    const config::Snapshot& s = config_.snapshot();
    const bool sync_effects = s.get_bool("wallpaper.sync_transitions");
    if (sync_effects && synced_) {
      wallpaper_ui::Effect effect = *synced_;
      effect.params.aspect_ratio = aspect_ratio;
      return effect;
    }
    const std::vector<wallpaper::Transition> pool = wallpaper::transitions_from(s.get_list("wallpaper.transition"));
    wallpaper_ui::Effect effect;
    effect.transition = wallpaper::pick_transition(pool, uniform);
    effect.params = wallpaper::randomize_params(
        effect.transition, static_cast<float>(s.get_number("wallpaper.edge_smoothness")), aspect_ratio, uniform
    );
    if (sync_effects) {
      synced_ = effect;
    }
    return effect;
  }

  void WallpaperManager::set_held(bool held) {
    if (held != held_) {
      held_ = held;
      if (!held_) {
        sync();
      }
    }
  }

  void WallpaperManager::sync() {
    if (!service_.ready()) {
      return; // WALL-08: nothing until the remembered wallpapers are known.
    }
    sync_kind(wallpapers_, wallpaper_ui::Kind::Wallpaper, config_.snapshot().get_bool("wallpaper.enabled"));
    sync_kind(backdrops_, wallpaper_ui::Kind::Backdrop, backdrop_wanted());
  }

  void WallpaperManager::sync_kind(Surfaces& surfaces, wallpaper_ui::Kind kind, bool wanted) {
    std::set<std::string> present;
    if (wanted) {
      for (const Glib::RefPtr<Gdk::Monitor>& monitor : monitors_of(monitors_)) {
        const std::string connector = monitor->get_connector().raw();
        present.insert(connector);
        if (surfaces.contains(connector) || held_) {
          continue;
        }
        kLog.debug("{} on {}", kind == wallpaper_ui::Kind::Wallpaper ? "wallpaper" : "backdrop", connector);
        wallpaper_ui::WallpaperSurface::Hooks hooks{
            .decode = [this, connector](
                          const std::string& path, int max_size,
                          std::function<void(services::WallpaperService::ImagePtr)> done
                      ) { service_.decode(path, coverage_for(connector), max_size, std::move(done)); },
            .pick = [this](float aspect_ratio) { return pick(aspect_ratio); },
        };
        auto surface = std::make_unique<wallpaper_ui::WallpaperSurface>(monitor, kind, look(), std::move(hooks));
        surface->set_span(wallpaper::compute_span(geometry_, connector));
        surface->show_path(service_.path_for(connector));
        surfaces.emplace(connector, std::move(surface));
      }
    }
    for (auto it = surfaces.begin(); it != surfaces.end();) {
      if (present.contains(it->first)) {
        ++it;
        continue;
      }
      kLog.debug("{} off {}", kind == wallpaper_ui::Kind::Wallpaper ? "wallpaper" : "backdrop", it->first);
      it->second->close();
      it = surfaces.erase(it);
    }
  }

  void WallpaperManager::restyle() {
    const wallpaper::FillMode mode = wallpaper::fill_mode_from(config_.snapshot().get_string("wallpaper.fill_mode"))
                                         .value_or(wallpaper::FillMode::Crop);
    const bool coverage_changed = [&] {
      for (const wallpaper::OutputGeometry& output : geometry_) {
        if (wallpaper::texture_coverage(geometry_, output.connector, mode)
            != wallpaper::texture_coverage(geometry_, output.connector, fill_mode_)) {
          return true;
        }
      }
      return false;
    }();
    fill_mode_ = mode;
    const wallpaper_ui::Look current = look();
    for (Surfaces* surfaces : {&wallpapers_, &backdrops_}) {
      for (auto& [connector, surface] : *surfaces) {
        surface->set_look(current);
        if (coverage_changed) {
          surface->reload();
        }
      }
    }
  }

  void WallpaperManager::show_selection() {
    // A new change: the outputs pick their shared effect afresh (the reference).
    synced_.reset();
    for (Surfaces* surfaces : {&wallpapers_, &backdrops_}) {
      for (auto& [connector, surface] : *surfaces) {
        surface->show_path(service_.path_for(connector));
      }
    }
  }

} // namespace shelly::ui
