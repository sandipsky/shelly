#include "ui/wallpaper/wallpaper_surface.hpp"

#include "core/log.hpp"

#include <algorithm>
#include <cmath>
#include <gdkmm/frameclock.h>
#include <gdkmm/glcontext.h>
#include <gdkmm/memorytexture.h>
#include <glibmm/main.h>
#include <gtk4-layer-shell.h>
#include <gtkmm/snapshot.h>

namespace shelly::ui::wallpaper_ui {

  namespace {

    constexpr log::Domain kLog{"wallpaper"};

    // Point 14: the window waits for its first wallpaper at most this long.
    constexpr unsigned kMostFirstFrameWaitMs = 2000;

    graphene_rect_t rect(double x, double y, double width, double height) {
      return GRAPHENE_RECT_INIT(
          static_cast<float>(x), static_cast<float>(y), static_cast<float>(width), static_cast<float>(height)
      );
    }

    GdkRGBA rgba(const GlRenderer::Color& color, float alpha) { return GdkRGBA{color[0], color[1], color[2], alpha}; }

    // Half the size, for an image larger than the GL can hold (point 9).
    services::WallpaperService::ImagePtr fit_texture_limit(services::WallpaperService::ImagePtr image, int limit) {
      if (!image || limit <= 0 || (image->width <= limit && image->height <= limit)) {
        return image;
      }
      auto copy = std::make_shared<services::WallpaperService::Image>(*image);
      int stride = copy->width * 4;
      while ((copy->width > limit || copy->height > limit) && copy->width > 1 && copy->height > 1) {
        wallpaper::halve_in_place(copy->pixels, copy->width, copy->height, stride);
      }
      return copy;
    }

  } // namespace

  // ---- Drawing without GL (point 11) -----------------------------------------------------------
  //
  // The same fill modes through wallpaper::placement(), a cross-fade in place of the effect,
  // and for the backdrop GTK's own blur.
  class WallpaperSurface::SoftView : public Gtk::Widget {
  public:
    explicit SoftView(WallpaperSurface& surface) : surface_(surface) { set_can_target(false); }

  protected:
    void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override {
      GtkSnapshot* raw = snapshot->gobj();
      const double width = get_width();
      const double height = get_height();
      const graphene_rect_t bounds = rect(0, 0, width, height);
      const Look& look = surface_.look_;
      const GdkRGBA fill = rgba(look.fill, 1.0F);
      gtk_snapshot_append_color(raw, &fill, &bounds);

      const bool backdrop = surface_.kind_ == Kind::Backdrop;
      const float blur = backdrop ? look.blur * 40.0F / std::max(1, get_scale_factor()) : 0.0F;
      if (blur >= 0.5F) {
        gtk_snapshot_push_blur(raw, blur);
      }
      gtk_snapshot_push_clip(raw, &bounds);
      const bool transitioning = surface_.changer_.transitioning() && surface_.incoming_.soft;
      if (transitioning) {
        gtk_snapshot_push_cross_fade(raw, surface_.changer_.progress());
        draw(raw, surface_.current_, width, height);
        gtk_snapshot_pop(raw);
        draw(raw, surface_.incoming_, width, height);
        gtk_snapshot_pop(raw);
      } else {
        draw(raw, surface_.current_, width, height);
      }
      gtk_snapshot_pop(raw);
      if (blur >= 0.5F) {
        gtk_snapshot_pop(raw);
      }
      if (backdrop && look.tint_intensity > 0.001F) {
        const GdkRGBA tint = rgba(look.tint, look.tint_intensity);
        gtk_snapshot_append_color(raw, &tint, &bounds);
      }
    }

  private:
    void draw(GtkSnapshot* raw, const Slot& slot, double width, double height) const {
      if (!slot.soft) {
        return;
      }
      const wallpaper::Placement place =
          wallpaper::placement(surface_.look_.fill_mode, width, height, slot.width, slot.height, surface_.span_);
      const graphene_rect_t image = rect(place.x, place.y, place.width, place.height);
      if (surface_.look_.fill_mode == wallpaper::FillMode::Repeat) {
        const graphene_rect_t bounds = rect(0, 0, width, height);
        gtk_snapshot_push_repeat(raw, &bounds, &image);
        gtk_snapshot_append_texture(raw, slot.soft->gobj(), &image);
        gtk_snapshot_pop(raw);
        return;
      }
      gtk_snapshot_append_scaled_texture(raw, slot.soft->gobj(), GSK_SCALING_FILTER_TRILINEAR, &image);
    }

    WallpaperSurface& surface_;
  };

  // ---- The surface -----------------------------------------------------------------------------

  WallpaperSurface::WallpaperSurface(const Glib::RefPtr<Gdk::Monitor>& monitor, Kind kind, Look look, Hooks hooks)
      : monitor_(monitor), connector_(monitor->get_connector().raw()), kind_(kind), look_(std::move(look)),
        hooks_(std::move(hooks)) {
    add_css_class("shelly-wallpaper-surface");
    set_decorated(false);
    set_title(kind_ == Kind::Wallpaper ? "Shelly wallpaper" : "Shelly backdrop");
    set_can_target(false);

    GtkWindow* window = gobj();
    gtk_layer_init_for_window(window);
    // ARCH-25: stable namespaces for compositor layer rules (niri's place-within-backdrop).
    gtk_layer_set_namespace(window, kind_ == Kind::Wallpaper ? "shelly-wallpaper" : "shelly-backdrop");
    gtk_layer_set_layer(window, GTK_LAYER_SHELL_LAYER_BACKGROUND);
    gtk_layer_set_monitor(window, monitor_->gobj());
    gtk_layer_set_keyboard_mode(window, GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);
    gtk_layer_set_exclusive_zone(window, -1);
    for (GtkLayerShellEdge edge :
         {GTK_LAYER_SHELL_EDGE_TOP, GTK_LAYER_SHELL_EDGE_BOTTOM, GTK_LAYER_SHELL_EDGE_LEFT,
          GTK_LAYER_SHELL_EDGE_RIGHT}) {
      gtk_layer_set_anchor(window, edge, TRUE);
    }

    area_.set_auto_render(true);
    area_.set_has_depth_buffer(false);
    area_.set_hexpand(true);
    area_.set_vexpand(true);
    area_.set_can_target(false);
    area_.signal_realize().connect(sigc::mem_fun(*this, &WallpaperSurface::on_area_realize), false);
    area_.signal_unrealize().connect(sigc::mem_fun(*this, &WallpaperSurface::on_area_unrealize), false);
    area_.signal_render().connect(sigc::mem_fun(*this, &WallpaperSurface::on_area_render), false);
    set_child(area_);

    // Never takes a click (the reference's click-through).
    signal_realize().connect([this] {
      if (const Glib::RefPtr<Gdk::Surface> surface = get_surface()) {
        clear_input();
        layout_ = surface->signal_layout().connect([this](int, int) { clear_input(); });
      }
    });

    present_timer_ = Glib::signal_timeout().connect(
        [this] {
          present_once();
          return false;
        },
        kMostFirstFrameWaitMs
    );
  }

  WallpaperSurface::~WallpaperSurface() {
    present_timer_.disconnect();
    layout_.disconnect();
    // A window GTK already destroyed has let go of its child (D143).
    if (gobj() == nullptr) {
      return;
    }
    if (tick_ != 0 && tick_widget_ != nullptr) {
      tick_widget_->remove_tick_callback(tick_);
      tick_ = 0;
    }
    // Unparenting the area unrealizes it, which frees the GL objects in its context.
    unset_child();
  }

  void WallpaperSurface::clear_input() {
    if (const Glib::RefPtr<Gdk::Surface> surface = get_surface()) {
      cairo_region_t* empty = cairo_region_create();
      gdk_surface_set_input_region(surface->gobj(), empty);
      cairo_region_destroy(empty);
    }
  }

  void WallpaperSurface::present_once() {
    present_timer_.disconnect();
    if (!shown_) {
      shown_ = true;
      present();
    }
  }

  float WallpaperSurface::aspect_ratio() const {
    Gdk::Rectangle geometry;
    monitor_->get_geometry(geometry);
    return geometry.get_height() > 0
        ? static_cast<float>(geometry.get_width()) / static_cast<float>(geometry.get_height())
        : 1.777F;
  }

  int WallpaperSurface::max_texture_size() const {
    // Before the context exists, a size every GL Shelly can run on holds (point 9).
    constexpr int kAssumed = 16384;
    return renderer_.ready() && renderer_.max_texture_size() > 0 ? renderer_.max_texture_size() : kAssumed;
  }

  // ---- Switching ------------------------------------------------------------------------------

  void WallpaperSurface::show_path(const std::string& path) {
    const std::optional<std::string> load = changer_.want(path);
    if (path.empty()) {
      release(current_);
      release(incoming_);
      redraw();
      present_once();
      return;
    }
    if (load) {
      request(*load);
    }
    redraw(); // A redirected transition changes direction.
    if (changer_.transitioning()) {
      start_ticking();
    }
  }

  void WallpaperSurface::request(const std::string& path) {
    std::weak_ptr<int> alive = alive_;
    hooks_.decode(path, max_texture_size(), [this, alive, path](services::WallpaperService::ImagePtr image) {
      if (!alive.expired()) {
        arrived(path, std::move(image));
      }
    });
  }

  void WallpaperSurface::arrived(const std::string& path, services::WallpaperService::ImagePtr image) {
    if (!image) {
      changer_.failed(path);
      present_once();
      return;
    }
    // The backdrop follows without a transition (the reference).
    const bool animate = kind_ == Kind::Wallpaper && look_.animate;
    const wallpaper::Changer::Arrival arrival = changer_.loaded(path, animate, look_.on_startup);
    Slot slot;
    slot.path = path;
    slot.width = image->width;
    slot.height = image->height;
    slot.pixels = std::move(image);
    switch (arrival) {
    case wallpaper::Changer::Arrival::Ignored:
      return;
    case wallpaper::Changer::Arrival::Shown:
      release(current_);
      release(incoming_);
      current_ = std::move(slot);
      break;
    case wallpaper::Changer::Arrival::FadeIn:
      release(current_);
      [[fallthrough]];
    case wallpaper::Changer::Arrival::Transition:
      release(incoming_);
      incoming_ = std::move(slot);
      effect_ = hooks_.pick(aspect_ratio());
      effect_.params.smoothness = look_.smoothness;
      start_ticking();
      break;
    }
    dirty_ = true;
    redraw();
    present_once();
  }

  void WallpaperSurface::reload() {
    if (changer_.transitioning()) {
      // A finished transition leaves one image to reload.
      const wallpaper::Changer::Step step = changer_.finish();
      if (step.promoted) {
        release(current_);
        current_ = std::move(incoming_);
        incoming_ = Slot{};
      } else {
        release(incoming_);
      }
      if (step.load) {
        request(*step.load);
      }
    }
    const std::string path = changer_.current();
    if (path.empty()) {
      redraw();
      return;
    }
    std::weak_ptr<int> alive = alive_;
    hooks_.decode(path, max_texture_size(), [this, alive, path](services::WallpaperService::ImagePtr image) {
      if (!alive.expired()) {
        reloaded(path, std::move(image));
      }
    });
  }

  void WallpaperSurface::reloaded(const std::string& path, services::WallpaperService::ImagePtr image) {
    if (!image || changer_.current() != path || current_.path != path) {
      return;
    }
    release(current_);
    current_.path = path;
    current_.width = image->width;
    current_.height = image->height;
    current_.pixels = std::move(image);
    dirty_ = true;
    redraw();
  }

  void WallpaperSurface::release(Slot& slot) {
    if (slot.gl.valid() && area_.get_realized()) {
      area_.make_current();
      if (!area_.has_error()) {
        renderer_.destroy(slot.gl);
      }
    }
    slot = Slot{};
  }

  void WallpaperSurface::set_look(const Look& look) {
    if (look == look_) {
      return;
    }
    look_ = look;
    dirty_ = true;
    redraw();
  }

  void WallpaperSurface::set_span(const wallpaper::Span& span) {
    if (span == span_) {
      return;
    }
    span_ = span;
    dirty_ = true;
    redraw();
  }

  void WallpaperSurface::redraw() {
    if (software_) {
      if (soft_) {
        // Pixels become textures here, where GTK can use them.
        for (Slot* slot : {&current_, &incoming_}) {
          if (slot->pixels && !slot->soft) {
            const services::WallpaperService::Image& image = *slot->pixels;
            auto bytes = Glib::Bytes::create(image.pixels.data(), image.pixels.size());
            slot->soft = Gdk::MemoryTexture::create(
                image.width, image.height, Gdk::MemoryTexture::Format::R8G8B8A8, bytes,
                static_cast<gsize>(image.width) * 4U
            );
            slot->pixels.reset();
          }
        }
        soft_->queue_draw();
      }
      return;
    }
    area_.queue_render();
  }

  // ---- Animation ------------------------------------------------------------------------------

  void WallpaperSurface::start_ticking() {
    if (tick_ != 0) {
      return;
    }
    last_frame_ = 0;
    tick_widget_ = software_ && soft_ ? static_cast<Gtk::Widget*>(soft_.get()) : static_cast<Gtk::Widget*>(&area_);
    tick_ = tick_widget_->add_tick_callback(sigc::mem_fun(*this, &WallpaperSurface::on_tick));
  }

  bool WallpaperSurface::on_tick(const Glib::RefPtr<Gdk::FrameClock>& clock) {
    const std::int64_t now = clock->get_frame_time();
    const double elapsed_ms = last_frame_ == 0 ? 0.0 : static_cast<double>(now - last_frame_) / 1000.0;
    last_frame_ = now;
    const wallpaper::Changer::Step step = changer_.advance(elapsed_ms, look_.duration_ms);
    if (step.finished) {
      if (step.promoted) {
        release(current_);
        current_ = std::move(incoming_);
        incoming_ = Slot{};
      } else {
        release(incoming_);
      }
      dirty_ = true;
      if (step.load) {
        request(*step.load);
      }
    }
    redraw();
    if (!changer_.transitioning()) {
      tick_ = 0;
      return false;
    }
    return true;
  }

  // ---- GL ---------------------------------------------------------------------------------------

  void WallpaperSurface::on_area_realize() {
    area_.make_current();
    if (area_.has_error()) {
      use_software("no GL context");
      return;
    }
    const Glib::RefPtr<Gdk::GLContext> context = area_.get_context();
    int major = 0;
    int minor = 0;
    context->get_version(major, minor);
    std::string error;
    if (!renderer_.init(context->get_use_es(), major, error)) {
      kLog.warning("cannot build the wallpaper shaders: {}", error);
      use_software("no shaders");
      return;
    }
    kLog.debug(
        "{} on {}: {} {}.{}", kind_ == Kind::Wallpaper ? "wallpaper" : "backdrop", connector_,
        context->get_use_es() ? "GLES" : "GL", major, minor
    );
    if (lost_) {
      // The textures went with the old context.
      lost_ = false;
      reload();
    }
  }

  void WallpaperSurface::on_area_unrealize() {
    area_.make_current();
    if (!area_.has_error() && renderer_.ready()) {
      renderer_.destroy(current_.gl);
      renderer_.destroy(incoming_.gl);
      renderer_.release();
    }
    current_.gl = {};
    incoming_.gl = {};
    if (!current_.path.empty() && !current_.pixels) {
      lost_ = true;
    }
  }

  void WallpaperSurface::upload(Slot& slot) {
    if (!slot.pixels || slot.gl.valid()) {
      return;
    }
    const services::WallpaperService::ImagePtr fitted = fit_texture_limit(slot.pixels, renderer_.max_texture_size());
    slot.gl = renderer_.upload(*fitted);
    slot.pixels.reset(); // Uploaded: the copy in memory is not kept.
  }

  bool WallpaperSurface::on_area_render(const Glib::RefPtr<Gdk::GLContext>&) {
    if (!renderer_.ready()) {
      return true;
    }
    upload(current_);
    upload(incoming_);

    GLint target = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &target);
    GLint viewport[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_VIEWPORT, viewport);
    int width = viewport[2];
    int height = viewport[3];
    if (width <= 0 || height <= 0) {
      const double scale = get_surface() ? get_surface()->get_scale() : 1.0;
      width = static_cast<int>(std::ceil(area_.get_width() * scale));
      height = static_cast<int>(std::ceil(area_.get_height() * scale));
    }

    GlRenderer::Frame frame;
    frame.from.texture = current_.gl.valid() ? &current_.gl : nullptr;
    if (changer_.transitioning() && incoming_.gl.valid()) {
      frame.to.texture = &incoming_.gl;
      frame.transition = effect_.transition;
      frame.params = effect_.params;
      frame.progress = changer_.progress();
    }
    frame.fill_mode = look_.fill_mode;
    frame.fill = look_.fill;
    frame.span = span_;
    frame.width = static_cast<float>(area_.get_width());
    frame.height = static_cast<float>(area_.get_height());

    if (kind_ == Kind::Backdrop) {
      GlRenderer::Post post;
      post.blur_radius = look_.blur * 40.0F;
      post.tint = look_.tint;
      post.tint_intensity = look_.tint_intensity;
      renderer_.draw_backdrop(frame, post, dirty_, static_cast<GLuint>(target), width, height);
      dirty_ = false;
    } else {
      renderer_.draw(frame, width, height);
    }
    return true;
  }

  void WallpaperSurface::use_software(const std::string& reason) {
    if (software_) {
      return;
    }
    kLog.warning(
        "{}: drawing the {} without GL ({}); transitions become a cross-fade", connector_,
        kind_ == Kind::Wallpaper ? "wallpaper" : "backdrop", reason
    );
    software_ = true;
    // Not from inside the area's own realize.
    Glib::signal_idle().connect_once([this, alive = std::weak_ptr<int>(alive_)] {
      if (alive.expired()) {
        return;
      }
      if (tick_ != 0 && tick_widget_ != nullptr) {
        tick_widget_->remove_tick_callback(tick_);
        tick_ = 0;
      }
      soft_ = std::make_unique<SoftView>(*this);
      soft_->set_hexpand(true);
      soft_->set_vexpand(true);
      set_child(*soft_);
      redraw();
      if (changer_.transitioning()) {
        start_ticking();
      }
    });
  }

} // namespace shelly::ui::wallpaper_ui
