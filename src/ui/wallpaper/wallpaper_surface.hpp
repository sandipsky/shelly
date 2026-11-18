#pragma once

#include "core/wallpaper.hpp"
#include "services/wallpaper_service.hpp"
#include "ui/wallpaper/gl_renderer.hpp"

#include <functional>
#include <gdkmm/monitor.h>
#include <gdkmm/texture.h>
#include <gtkmm/glarea.h>
#include <gtkmm/window.h>
#include <memory>
#include <sigc++/connection.h>
#include <string>

namespace shelly::ui::wallpaper_ui {

  // What a surface is.
  enum class Kind {
    Wallpaper, // shelly-wallpaper: the wallpaper, with transitions (WALL-05).
    Backdrop,  // shelly-backdrop: a blurred, tinted copy for niri's overview (WALL-02).
  };

  // How a surface draws, from the config.
  struct Look {
    wallpaper::FillMode fill_mode = wallpaper::FillMode::Crop;
    GlRenderer::Color fill{0.0F, 0.0F, 0.0F, 1.0F};
    float smoothness = 0.3F;
    double duration_ms = 1500.0;
    bool animate = true;     // An effect is in the pool and GTK's animations are on (point 8).
    bool on_startup = false; // wallpaper.transition_on_startup.
    // Backdrop only.
    float blur = 0.5F;
    float tint_intensity = 0.3F;
    GlRenderer::Color tint{0.0F, 0.0F, 0.0F, 1.0F};

    bool operator==(const Look&) const = default;
  };

  // The effect and parameters one transition uses.
  struct Effect {
    wallpaper::Transition transition = wallpaper::Transition::Fade;
    wallpaper::TransitionParams params;
  };

  // One output's wallpaper or backdrop (docs/parity/wallpaper.md, "Rendering"): a layer
  // surface on the background layer, anchored to every edge, exclusive zone −1, never
  // taking input, holding a GtkGLArea (ARCH-23). Without GL it draws with GTK and
  // cross-fades (point 11).
  //
  // It keeps the reference's switching rules through wallpaper::Changer: the current
  // wallpaper stays until the next is decoded (WALL-05), a transition can run back or queue
  // the next request. The window is shown once its first wallpaper is ready, so the fill
  // never flashes before it (point 14).
  class WallpaperSurface : public Gtk::Window {
  public:
    struct Hooks {
      // Decodes `path` for this output, at most `max_size` a side.
      std::function<
          void(const std::string& path, int max_size, std::function<void(services::WallpaperService::ImagePtr)>)>
          decode;
      // The effect of the next transition, for an output of this aspect ratio.
      std::function<Effect(float aspect_ratio)> pick;
    };

    WallpaperSurface(const Glib::RefPtr<Gdk::Monitor>& monitor, Kind kind, Look look, Hooks hooks);
    ~WallpaperSurface() override;
    WallpaperSurface(const WallpaperSurface&) = delete;
    WallpaperSurface& operator=(const WallpaperSurface&) = delete;

    [[nodiscard]] const std::string& connector() const { return connector_; }

    // Shows `path` ("" for the fill alone).
    void show_path(const std::string& path);
    void set_look(const Look& look);
    void set_span(const wallpaper::Span& span);
    // Decodes the shown wallpaper again (its coverage changed) and swaps it in place.
    void reload();

  private:
    struct Slot {
      std::string path;
      services::WallpaperService::ImagePtr pixels; // Until uploaded or turned into a texture.
      GlRenderer::Texture gl;
      Glib::RefPtr<Gdk::Texture> soft;
      int width = 0;
      int height = 0;
    };
    class SoftView;

    void request(const std::string& path);
    void arrived(const std::string& path, services::WallpaperService::ImagePtr image);
    void reloaded(const std::string& path, services::WallpaperService::ImagePtr image);
    void release(Slot& slot);
    void start_ticking();
    bool on_tick(const Glib::RefPtr<Gdk::FrameClock>& clock);
    void redraw();
    void present_once();
    void use_software(const std::string& reason);
    [[nodiscard]] float aspect_ratio() const;
    [[nodiscard]] int max_texture_size() const;

    void on_area_realize();
    void on_area_unrealize();
    bool on_area_render(const Glib::RefPtr<Gdk::GLContext>& context);
    void upload(Slot& slot);
    void clear_input();

    Glib::RefPtr<Gdk::Monitor> monitor_;
    std::string connector_;
    Kind kind_;
    Look look_;
    Hooks hooks_;
    wallpaper::Changer changer_;
    Slot current_;
    Slot incoming_;
    Effect effect_;
    wallpaper::Span span_;
    Gtk::GLArea area_;
    std::unique_ptr<SoftView> soft_;
    GlRenderer renderer_;
    bool software_ = false;
    bool lost_ = false;  // The GL context went away with the textures.
    bool dirty_ = true;  // The backdrop's offscreen copy must be made again.
    bool shown_ = false; // Presented.
    guint tick_ = 0;
    Gtk::Widget* tick_widget_ = nullptr; // The area, or the view that replaced it.
    std::int64_t last_frame_ = 0;
    sigc::connection present_timer_;
    sigc::connection layout_;
    // Decode results check this, so none lands after the surface is gone.
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
  };

} // namespace shelly::ui::wallpaper_ui
