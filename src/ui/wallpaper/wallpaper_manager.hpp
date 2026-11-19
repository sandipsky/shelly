#pragma once

#include "compositor/backend.hpp"
#include "core/config/store.hpp"
#include "core/wallpaper.hpp"
#include "services/wallpaper_service.hpp"
#include "ui/wallpaper/wallpaper_surface.hpp"

#include <giomm/listmodel.h>
#include <map>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::ui {

  // The wallpaper and the backdrop on every output (WALL-01 to WALL-08, MON-01, MON-04;
  // docs/parity/wallpaper.md). One wallpaper surface per output while wallpaper.enabled,
  // and on niri one backdrop surface per output while backdrop.enabled. Outputs that come
  // and go get and lose theirs without a restart; a change of geometry or fill mode
  // decodes the wallpaper again at the size it now needs.
  //
  // Nothing is drawn until the service has read the remembered wallpapers (WALL-08).
  class WallpaperManager {
  public:
    WallpaperManager(config::Store& config, compositor::Backend& compositor, services::WallpaperService& service);
    ~WallpaperManager();
    WallpaperManager(const WallpaperManager&) = delete;
    WallpaperManager& operator=(const WallpaperManager&) = delete;

    // LOCK-24: while the session is locked no new surface is made. gtk4-layer-shell turns
    // any non-lock surface this process makes while it holds a lock into a stub that never
    // shows, even after the unlock; outputs that arrive meanwhile get theirs afterwards.
    void set_held(bool held);

  private:
    using Surfaces = std::map<std::string, std::unique_ptr<wallpaper_ui::WallpaperSurface>>;

    [[nodiscard]] wallpaper_ui::Look look() const;
    [[nodiscard]] wallpaper::Coverage coverage_for(const std::string& connector) const;
    [[nodiscard]] bool backdrop_wanted() const;
    [[nodiscard]] wallpaper_ui::Effect pick(float aspect_ratio);
    void follow_monitors();
    void sync();
    bool held_ = false;
    void sync_kind(Surfaces& surfaces, wallpaper_ui::Kind kind, bool wanted);
    void restyle();
    void refresh_geometry();
    void show_selection();

    config::Store& config_;
    compositor::Backend& compositor_;
    services::WallpaperService& service_;
    Glib::RefPtr<Gio::ListModel> monitors_;
    std::vector<wallpaper::OutputGeometry> geometry_;
    wallpaper::FillMode fill_mode_ = wallpaper::FillMode::Crop;
    // With sync_transitions, the effect every output uses for the current change.
    std::optional<wallpaper_ui::Effect> synced_;
    Surfaces wallpapers_;
    Surfaces backdrops_;
    std::vector<sigc::connection> connections_;
    std::vector<sigc::connection> monitor_connections_;
  };

} // namespace shelly::ui
