// The transition phases (cover, entering, exiting back from where it stands) follow
// Noctalia v5.5.0's src/shell/lockscreen/lock_surface.cpp. Copyright (c) 2026 noctalia-dev.
// MIT licence; see THIRD_PARTY_NOTICES.md.

#include "ui/lock/lock_window.hpp"

#include "core/log.hpp"
#include "core/tokens.hpp"
#include "ui/components/button.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/stylesheet.hpp"
#include "ui/components/thumbnail.hpp"
#include "ui/lock/lock_screen.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <gdkmm/frameclock.h>
#include <gdkmm/glcontext.h>
#include <gdkmm/memorytexture.h>
#include <glibmm/main.h>
#include <gtk/gtk.h>
#include <gtkmm/eventcontrollerkey.h>
#include <gtkmm/eventcontrollermotion.h>
#include <gtkmm/eventcontrollerscroll.h>
#include <gtkmm/gestureclick.h>
#include <gtkmm/gesturelongpress.h>
#include <gtkmm/snapshot.h>

namespace shelly::ui::lock_ui {

  namespace {

    constexpr log::Domain kLog{"lockscreen"};

    graphene_rect_t rect(double x, double y, double width, double height) {
      return GRAPHENE_RECT_INIT(
          static_cast<float>(x), static_cast<float>(y), static_cast<float>(width), static_cast<float>(height)
      );
    }

    GtkEditable* editable(Gtk::Text& text) { return GTK_EDITABLE(text.gobj()); }

  } // namespace

  // ---- Drawing without GL --------------------------------------------------------------------
  //
  // The image with the fill mode, GTK's own blur, and the tint; no transitions. Without GL
  // the window is drawn by GTK's Cairo renderer, where the blur costs tens of milliseconds
  // at full size, so the finished background is rendered to a texture once and that is
  // what every frame draws: the steps then animate over a plain image (LOCK-03, NFR-01).
  class LockWindow::SoftBackground : public Gtk::Widget {
  public:
    explicit SoftBackground(LockWindow& window) : window_(window) { set_can_target(false); }

  protected:
    void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override {
      const int width = get_width();
      const int height = get_height();
      if (width <= 0 || height <= 0) {
        return;
      }
      const int scale = std::max(1, get_scale_factor());
      const Glib::RefPtr<Gdk::Texture>& source = window_.soft_texture_;
      if (!cache_
          || source != cached_source_
          || !(window_.look_ == cached_look_)
          || width != cached_width_
          || height != cached_height_
          || scale != cached_scale_) {
        cache_ = render(width, height, scale);
        cached_source_ = source;
        cached_look_ = window_.look_;
        cached_width_ = width;
        cached_height_ = height;
        cached_scale_ = scale;
      }
      if (cache_) {
        const graphene_rect_t bounds = rect(0, 0, width, height);
        gtk_snapshot_append_texture(snapshot->gobj(), cache_->gobj(), &bounds);
      } else {
        draw(snapshot->gobj(), width, height, scale); // No renderer to draw it ahead with.
      }
    }

  private:
    // The background at the output's own pixels, drawn once by the window's renderer.
    Glib::RefPtr<Gdk::Texture> render(int width, int height, int scale) {
      GtkNative* native = gtk_widget_get_native(GTK_WIDGET(gobj()));
      GskRenderer* renderer = native != nullptr ? gtk_native_get_renderer(native) : nullptr;
      if (renderer == nullptr) {
        return {};
      }
      GtkSnapshot* offscreen = gtk_snapshot_new();
      gtk_snapshot_scale(offscreen, static_cast<float>(scale), static_cast<float>(scale));
      draw(offscreen, width, height, scale);
      GskRenderNode* node = gtk_snapshot_free_to_node(offscreen);
      if (node == nullptr) {
        return {};
      }
      const graphene_rect_t viewport = rect(0, 0, width * scale, height * scale);
      GdkTexture* texture = gsk_renderer_render_texture(renderer, node, &viewport);
      gsk_render_node_unref(node);
      return texture != nullptr ? Glib::wrap(texture) : Glib::RefPtr<Gdk::Texture>{};
    }

    void draw(GtkSnapshot* raw, double width, double height, int scale) const {
      const graphene_rect_t bounds = rect(0, 0, width, height);
      const Look& look = window_.look_;
      const GdkRGBA fill{look.fill[0], look.fill[1], look.fill[2], 1.0F};
      gtk_snapshot_append_color(raw, &fill, &bounds);
      const Glib::RefPtr<Gdk::Texture>& texture = window_.soft_texture_;
      if (texture) {
        const float blur = look.blur * 40.0F / static_cast<float>(scale);
        if (blur >= 0.5F) {
          gtk_snapshot_push_blur(raw, blur);
        }
        gtk_snapshot_push_clip(raw, &bounds);
        const wallpaper::FillMode mode = window_.capture_image_ ? wallpaper::FillMode::Stretch : look.fill_mode;
        const wallpaper::Placement place =
            wallpaper::placement(mode, width, height, texture->get_width(), texture->get_height(), wallpaper::Span{});
        const graphene_rect_t image = rect(place.x, place.y, place.width, place.height);
        if (mode == wallpaper::FillMode::Repeat) {
          gtk_snapshot_push_repeat(raw, &bounds, &image);
          gtk_snapshot_append_texture(raw, texture->gobj(), &image);
          gtk_snapshot_pop(raw);
        } else {
          gtk_snapshot_append_scaled_texture(raw, texture->gobj(), GSK_SCALING_FILTER_TRILINEAR, &image);
        }
        gtk_snapshot_pop(raw);
        if (blur >= 0.5F) {
          gtk_snapshot_pop(raw);
        }
      }
      if (look.tint_intensity > 0.001F) {
        const GdkRGBA tint{look.tint[0], look.tint[1], look.tint[2], look.tint_intensity};
        gtk_snapshot_append_color(raw, &tint, &bounds);
      }
    }

    LockWindow& window_;
    Glib::RefPtr<Gdk::Texture> cache_;
    Glib::RefPtr<Gdk::Texture> cached_source_;
    Look cached_look_;
    int cached_width_ = 0;
    int cached_height_ = 0;
    int cached_scale_ = 0;
  };

  // ---- A container that lifts its child --------------------------------------------------------
  //
  // LOCK-03: the cover slides up as it fades. The child is allocated the whole area and
  // moved by a transform, so nothing is laid out again while it moves.
  class LockWindow::LiftBin : public Gtk::Widget {
  public:
    LiftBin() {
      set_can_target(false);
      signal_destroy().connect([this] { unset_child(); });
    }
    ~LiftBin() override { unset_child(); }
    LiftBin(const LiftBin&) = delete;
    LiftBin& operator=(const LiftBin&) = delete;

    void set_child(Gtk::Widget& child) {
      unset_child();
      child_ = &child;
      child.set_parent(*this);
      child.signal_destroy().connect([this] { child_ = nullptr; });
    }

    void unset_child() {
      if (child_ != nullptr) {
        child_->unparent();
        child_ = nullptr;
      }
    }

    void set_lift(float pixels) {
      if (pixels != lift_) {
        lift_ = pixels;
        queue_allocate();
      }
    }

  protected:
    Gtk::SizeRequestMode get_request_mode_vfunc() const override { return Gtk::SizeRequestMode::CONSTANT_SIZE; }

    void measure_vfunc(
        Gtk::Orientation orientation, int for_size, int& minimum, int& natural, int& minimum_baseline,
        int& natural_baseline
    ) const override {
      minimum = natural = 0;
      minimum_baseline = natural_baseline = -1;
      if (child_ != nullptr && child_->get_visible()) {
        int ignored_minimum = -1;
        int ignored_natural = -1;
        child_->measure(orientation, for_size, minimum, natural, ignored_minimum, ignored_natural);
      }
    }

    void size_allocate_vfunc(int width, int height, int) override {
      if (child_ == nullptr || !child_->get_visible()) {
        return;
      }
      const graphene_point_t offset = GRAPHENE_POINT_INIT(0.0F, -lift_);
      gtk_widget_allocate(child_->gobj(), width, height, -1, gsk_transform_translate(nullptr, &offset));
    }

  private:
    Gtk::Widget* child_ = nullptr;
    float lift_ = 0.0F;
  };

  // ---- The window -------------------------------------------------------------------------------

  LockWindow::LockWindow(LockScreen& controller, const Glib::RefPtr<Gdk::Monitor>& monitor, bool blackout)
      : owner_(controller), monitor_(monitor), connector_(monitor->get_connector().raw()), blackout_(blackout) {
    add_css_class(kRootClass);
    add_css_class("shelly-lock-window");
    set_decorated(false);
    set_title("Shelly lock screen");

    overlay_ = Gtk::make_managed<Gtk::Overlay>();
    set_child(*overlay_);

    if (blackout_) {
      // An output not chosen in [lockscreen] monitors stays black (LOCK-07).
      auto* black = Gtk::make_managed<Gtk::Box>();
      black->add_css_class("shelly-lock-blackout");
      black->set_hexpand(true);
      black->set_vexpand(true);
      overlay_->set_child(*black);
    } else {
      background_ = Gtk::make_managed<Gtk::GLArea>();
      background_->set_auto_render(true);
      background_->set_has_depth_buffer(false);
      background_->set_hexpand(true);
      background_->set_vexpand(true);
      background_->set_can_target(false);
      background_->signal_realize().connect(sigc::mem_fun(*this, &LockWindow::on_background_realize), false);
      background_->signal_unrealize().connect(sigc::mem_fun(*this, &LockWindow::on_background_unrealize), false);
      background_->signal_render().connect(sigc::mem_fun(*this, &LockWindow::on_background_render), false);
      overlay_->set_child(*background_);
      build_content();
    }

    cover_area_ = Gtk::make_managed<Gtk::GLArea>();
    cover_area_->set_auto_render(true);
    cover_area_->set_has_depth_buffer(false);
    cover_area_->set_hexpand(true);
    cover_area_->set_vexpand(true);
    cover_area_->set_can_target(false);
    cover_area_->set_visible(false);
    cover_area_->signal_realize().connect(sigc::mem_fun(*this, &LockWindow::on_cover_realize), false);
    cover_area_->signal_unrealize().connect(sigc::mem_fun(*this, &LockWindow::on_cover_unrealize), false);
    cover_area_->signal_render().connect(sigc::mem_fun(*this, &LockWindow::on_cover_render), false);
    overlay_->add_overlay(*cover_area_);

    connect_input();
    // GDK can list a monitor plugged in while locked before its connector (D192).
    monitor_->property_connector().signal_changed().connect([this] {
      connector_ = monitor_->get_connector().raw();
      if (LockScreen* screen = owner()) {
        screen->window_renamed(*this);
      }
    });
    property_is_active().signal_changed().connect([this] {
      if (LockScreen* screen = owner()) {
        screen->window_active(*this, is_active());
      }
    });
    signal_map().connect([this] {
      if (phase_ == Phase::None) {
        report_shown();
      }
    });
    // The library destroys the window when the lock ends or the output goes.
    signal_destroy().connect([this] {
      if (tick_ != 0) {
        remove_tick_callback(tick_);
        tick_ = 0;
      }
      stop_waiting_for_paint();
      shake_timer_.disconnect();
      if (LockScreen* screen = owner()) {
        detached_ = true;
        screen->window_gone(*this);
      }
    });
  }

  LockWindow::~LockWindow() {
    alive_.reset();
    stop_waiting_for_paint();
    shake_timer_.disconnect();
  }

  void LockWindow::stop_waiting_for_paint() {
    if (painted_clock_ != nullptr) {
      g_signal_handler_disconnect(painted_clock_, after_paint_);
      g_object_unref(painted_clock_);
      painted_clock_ = nullptr;
      after_paint_ = 0;
    }
  }

  void LockWindow::build_content() {
    auto* steps = Gtk::make_managed<Gtk::Overlay>();
    steps->set_hexpand(true);
    steps->set_vexpand(true);

    // Step 2, Sign-in (LOCK-02).
    sign_in_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, tokens::space_3);
    sign_in_->add_css_class("shelly-lock-sign-in");
    sign_in_->set_halign(Gtk::Align::CENTER);
    sign_in_->set_valign(Gtk::Align::CENTER);
    avatar_ = Gtk::make_managed<Gtk::Box>();
    avatar_->add_css_class("shelly-lock-avatar");
    avatar_->set_halign(Gtk::Align::CENTER);
    avatar_->set_size_request(tokens::lock_avatar, tokens::lock_avatar);
    avatar_->set_overflow(Gtk::Overflow::HIDDEN);
    sign_in_->append(*avatar_);
    name_ = Gtk::make_managed<Gtk::Label>();
    name_->add_css_class("shelly-lock-name");
    name_->set_ellipsize(Pango::EllipsizeMode::END);
    name_->set_max_width_chars(32);
    sign_in_->append(*name_);

    field_ = Gtk::make_managed<TextField>(glyphs::glyph("lock"));
    field_->add_css_class("shelly-lock-field");
    field_->add_css_class("large"); // The same field as the launcher's search (D256).
    field_->set_size_request(tokens::lock_field_width, -1);
    field_->set_halign(Gtk::Align::CENTER);
    Gtk::Text& text = field_->entry();
    // LOCK-23: memory locked against swapping and wiped when freed.
    GtkEntryBuffer* buffer = gtk_password_entry_buffer_new();
    gtk_text_set_buffer(text.gobj(), buffer);
    g_object_unref(buffer);
    text.set_visibility(false);
    text.set_input_purpose(Gtk::InputPurpose::PASSWORD);
    text.set_input_hints(Gtk::InputHints::NO_SPELLCHECK | Gtk::InputHints::NO_EMOJI | Gtk::InputHints::PRIVATE);
    text.set_placeholder_text("Password");
    // LOCK-25: no context menu, no emoji chooser; both are popovers.
    gtk_widget_action_set_enabled(GTK_WIDGET(text.gobj()), "menu.popup", FALSE);
    gtk_widget_action_set_enabled(GTK_WIDGET(text.gobj()), "misc.insert-emoji", FALSE);
    auto menu_click = Gtk::GestureClick::create();
    menu_click->set_button(GDK_BUTTON_SECONDARY);
    menu_click->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    menu_click->signal_pressed().connect([raw = menu_click.get()](int, double, double) {
      raw->set_state(Gtk::EventSequenceState::CLAIMED);
    });
    field_->add_controller(menu_click);
    auto long_press = Gtk::GestureLongPress::create();
    long_press->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    long_press->signal_pressed().connect([raw = long_press.get()](double, double) {
      raw->set_state(Gtk::EventSequenceState::CLAIMED);
    });
    field_->add_controller(long_press);
    text.signal_changed().connect([this] {
      if (!updating_field_ && home_) {
        if (LockScreen* screen = owner()) {
          screen->field_changed(*this);
        }
      }
    });
    text.signal_activate().connect([this] {
      if (home_) {
        if (LockScreen* screen = owner()) {
          screen->field_activated(*this);
        }
      }
    });
    text.set_editable(false);
    text.set_can_focus(false);
    sign_in_->append(*field_);

    status_ = Gtk::make_managed<Gtk::Label>(std::string{lock::kReadyHint});
    status_->add_css_class("shelly-lock-status");
    status_->set_ellipsize(Pango::EllipsizeMode::END);
    status_->set_max_width_chars(48);
    sign_in_->append(*status_);

    actions_box_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    actions_box_->add_css_class("shelly-lock-actions");
    actions_box_->set_halign(Gtk::Align::CENTER);
    sign_in_->append(*actions_box_);
    steps->set_child(*sign_in_);

    // Step 1, Cover (LOCK-01): no user information.
    cover_box_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, tokens::space_2);
    cover_box_->add_css_class("shelly-lock-cover");
    cover_box_->set_halign(Gtk::Align::CENTER);
    cover_box_->set_valign(Gtk::Align::CENTER);
    clock_ = Gtk::make_managed<Gtk::Label>();
    clock_->add_css_class("shelly-lock-clock");
    date_ = Gtk::make_managed<Gtk::Label>();
    date_->add_css_class("shelly-lock-date");
    cover_box_->append(*clock_);
    cover_box_->append(*date_);
    lift_ = Gtk::make_managed<LiftBin>();
    lift_->set_child(*cover_box_);
    steps->add_overlay(*lift_);

    overlay_->add_overlay(*steps);
    apply_steps();
  }

  void LockWindow::connect_input() {
    // Every key reaches the LockScreen first (capture phase): it decides the step, routes
    // text to the window that holds the password, and handles Escape (LOCK-03, LOCK-04).
    auto keys = Gtk::EventControllerKey::create();
    keys->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    keys->signal_key_pressed().connect(
        [this](guint keyval, guint, Gdk::ModifierType state) {
          LockScreen* screen = owner();
          return screen != nullptr && screen->key_pressed(*this, keyval, state);
        },
        false
    );
    add_controller(keys);

    auto click = Gtk::GestureClick::create();
    click->set_button(0);
    click->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    click->signal_pressed().connect([this](int, double, double) {
      if (LockScreen* screen = owner()) {
        screen->pointer_input(*this);
      }
    });
    add_controller(click);

    auto scroll = Gtk::EventControllerScroll::create();
    scroll->set_flags(Gtk::EventControllerScroll::Flags::BOTH_AXES);
    scroll->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    scroll->signal_scroll().connect(
        [this](double, double) {
          if (LockScreen* screen = owner()) {
            screen->pointer_input(*this);
          }
          return false;
        },
        false
    );
    add_controller(scroll);

    auto motion = Gtk::EventControllerMotion::create();
    motion->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    motion->signal_enter().connect([this](double x, double y) {
      enter_x_ = x;
      enter_y_ = y;
    });
    motion->signal_motion().connect([this](double x, double y) {
      if (enter_x_ < 0.0) {
        enter_x_ = x;
        enter_y_ = y;
        return;
      }
      if (LockScreen* screen = owner()) {
        screen->pointer_motion(*this, std::hypot(x - enter_x_, y - enter_y_));
      }
    });
    add_controller(motion);
  }

  // ---- Background ----------------------------------------------------------------------------

  void LockWindow::set_look(const Look& look) {
    if (look == look_) {
      return;
    }
    look_ = look;
    dirty_ = true;
    if (soft_ != nullptr) {
      soft_->queue_draw();
    } else if (background_ != nullptr) {
      background_->queue_render();
    }
  }

  void LockWindow::set_image(services::WallpaperService::ImagePtr image) {
    image_ = std::move(image);
    capture_image_.reset();
    soft_texture_.reset();
    if (image_ && software_) {
      auto bytes = Glib::Bytes::create(image_->pixels.data(), image_->pixels.size());
      soft_texture_ = Gdk::MemoryTexture::create(
          image_->width, image_->height, Gdk::MemoryTexture::Format::R8G8B8A8, bytes,
          static_cast<gsize>(image_->width) * 4U
      );
    }
    if (background_ != nullptr && background_->get_realized() && image_texture_.valid()) {
      background_->make_current();
      if (!background_->has_error()) {
        background_gl_.destroy(image_texture_);
      }
    }
    image_texture_ = {};
    dirty_ = true;
    if (soft_ != nullptr) {
      soft_->queue_draw();
    } else if (background_ != nullptr) {
      background_->queue_render();
    }
  }

  void LockWindow::set_capture_image(std::shared_ptr<const lock::Image> capture) {
    set_image(nullptr);
    capture_image_ = std::move(capture);
    if (capture_image_ && software_) {
      auto bytes = Glib::Bytes::create(capture_image_->rgba.data(), capture_image_->rgba.size());
      soft_texture_ = Gdk::MemoryTexture::create(
          capture_image_->width, capture_image_->height, Gdk::MemoryTexture::Format::R8G8B8A8, bytes,
          static_cast<gsize>(capture_image_->width) * 4U
      );
    }
    dirty_ = true;
    if (soft_ != nullptr) {
      soft_->queue_draw();
    } else if (background_ != nullptr) {
      background_->queue_render();
    }
  }

  void LockWindow::on_background_realize() {
    background_->make_current();
    if (background_->has_error()) {
      use_software();
      return;
    }
    const Glib::RefPtr<Gdk::GLContext> context = background_->get_context();
    int major = 0;
    int minor = 0;
    context->get_version(major, minor);
    std::string error;
    if (!background_gl_.init(context->get_use_es(), major, error, wallpaper_ui::GlRenderer::Use::Still)) {
      kLog.warning("cannot build the lock background's shaders: {}", error);
      use_software();
      return;
    }
    dirty_ = true;
  }

  void LockWindow::on_background_unrealize() {
    background_->make_current();
    if (!background_->has_error() && background_gl_.ready()) {
      background_gl_.destroy(image_texture_);
      background_gl_.release();
    }
    image_texture_ = {};
  }

  bool LockWindow::on_background_render(const Glib::RefPtr<Gdk::GLContext>&) {
    if (!background_gl_.ready()) {
      return true;
    }
    if (!image_texture_.valid()) {
      if (capture_image_) {
        image_texture_ = background_gl_.upload(*capture_image_);
      } else if (image_) {
        image_texture_ = background_gl_.upload(*image_);
      }
    }
    GLint target = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &target);
    GLint viewport[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_VIEWPORT, viewport);
    int width = viewport[2];
    int height = viewport[3];
    if (width <= 0 || height <= 0) {
      const double scale = get_surface() ? get_surface()->get_scale() : 1.0;
      width = static_cast<int>(std::ceil(background_->get_width() * scale));
      height = static_cast<int>(std::ceil(background_->get_height() * scale));
    }
    wallpaper_ui::GlRenderer::Frame frame;
    frame.from.texture = image_texture_.valid() ? &image_texture_ : nullptr;
    frame.fill_mode = capture_image_ ? wallpaper::FillMode::Stretch : look_.fill_mode;
    frame.fill = look_.fill;
    frame.width = static_cast<float>(background_->get_width());
    frame.height = static_cast<float>(background_->get_height());
    wallpaper_ui::GlRenderer::Post post;
    post.blur_radius = look_.blur * 40.0F;
    post.tint = look_.tint;
    post.tint_intensity = look_.tint_intensity;
    background_gl_.draw_backdrop(frame, post, dirty_, static_cast<GLuint>(target), width, height);
    dirty_ = false;
    return true;
  }

  void LockWindow::use_software() {
    if (software_) {
      return;
    }
    kLog.warning("{}: drawing the lock screen without GL; it locks and unlocks without a transition", connector_);
    software_ = true;
    phase_ = Phase::None;
    // Not from inside the area's own realize.
    Glib::signal_idle().connect_once([this, alive = std::weak_ptr<int>(alive_)] {
      if (alive.expired() || overlay_ == nullptr) {
        return;
      }
      soft_ = Gtk::make_managed<SoftBackground>(*this);
      soft_->set_hexpand(true);
      soft_->set_vexpand(true);
      overlay_->set_child(*soft_);
      background_ = nullptr;
      cover_area_->set_visible(false);
      if (capture_image_) {
        set_capture_image(capture_image_);
      } else if (image_) {
        set_image(image_);
      }
      soft_->queue_draw();
    });
  }

  // ---- Transitions -------------------------------------------------------------------------------

  void LockWindow::set_transition(
      std::shared_ptr<const lock::Image> capture, std::optional<lock::Effect> effect, double duration_ms
  ) {
    if (!capture || !effect || software_ || blackout_) {
      phase_ = Phase::None;
      cover_area_->set_visible(false);
      return;
    }
    transition_image_ = std::move(capture);
    effect_ = effect;
    duration_ms_ = std::max(1.0, duration_ms);
    phase_ = Phase::Cover;
    time_ = 0.0F;
    progress_ = 0.0F;
    cover_area_->set_visible(true);
  }

  bool LockWindow::input_ready() const { return phase_ == Phase::None || phase_ == Phase::Stable; }

  void LockWindow::begin_enter() {
    if (phase_ == Phase::Cover && cover_texture_.valid()) {
      phase_ = Phase::Entering;
      start_ticking();
      return;
    }
    if (phase_ == Phase::Cover) {
      // The cover never got its texture (no GL here): show the lock screen at once.
      phase_ = Phase::None;
      cover_area_->set_visible(false);
    }
    report_shown();
  }

  void LockWindow::begin_exit() {
    if ((phase_ == Phase::Stable || phase_ == Phase::Entering || phase_ == Phase::Cover)
        && cover_texture_.valid()
        && !software_) {
      phase_ = Phase::Exiting;
      cover_area_->set_visible(true);
      start_ticking();
      return;
    }
    phase_ = Phase::ExitDone;
    if (LockScreen* screen = owner()) {
      screen->exit_finished(*this);
    }
  }

  void LockWindow::on_cover_realize() {
    cover_area_->make_current();
    if (cover_area_->has_error()) {
      return;
    }
    const Glib::RefPtr<Gdk::GLContext> context = cover_area_->get_context();
    int major = 0;
    int minor = 0;
    context->get_version(major, minor);
    std::string error;
    if (!cover_gl_.init(context->get_use_es(), major, error, wallpaper_ui::GlRenderer::Use::Cover)) {
      kLog.warning("cannot build the lock transition's shader: {}", error);
      return;
    }
    if (transition_image_) {
      cover_texture_ = cover_gl_.upload(*transition_image_);
    }
  }

  void LockWindow::on_cover_unrealize() {
    cover_area_->make_current();
    if (!cover_area_->has_error() && cover_gl_.ready()) {
      cover_gl_.destroy(cover_texture_);
      cover_gl_.release();
    }
    cover_texture_ = {};
  }

  bool LockWindow::on_cover_render(const Glib::RefPtr<Gdk::GLContext>&) {
    GLint viewport[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_VIEWPORT, viewport);
    if (!cover_gl_.ready() || !effect_ || viewport[2] <= 0 || viewport[3] <= 0) {
      glClearColor(0.0F, 0.0F, 0.0F, 0.0F);
      glClear(GL_COLOR_BUFFER_BIT);
      return true;
    }
    cover_gl_.draw_cover(cover_texture_, effect_->transition, progress_, effect_->params, viewport[2], viewport[3]);
    return true;
  }

  // ---- Animation -------------------------------------------------------------------------------

  void LockWindow::start_ticking() {
    if (tick_ != 0) {
      return;
    }
    last_frame_ = 0;
    tick_ = add_tick_callback(sigc::mem_fun(*this, &LockWindow::on_tick));
  }

  bool LockWindow::on_tick(const Glib::RefPtr<Gdk::FrameClock>& clock) {
    const std::int64_t now = clock->get_frame_time();
    const double elapsed_ms = last_frame_ == 0 ? 0.0 : static_cast<double>(now - last_frame_) / 1000.0;
    last_frame_ = now;
    bool running = false;

    if (phase_ == Phase::Entering) {
      time_ = std::min(1.0F, time_ + static_cast<float>(elapsed_ms / duration_ms_));
      progress_ = wallpaper::progress_at(time_);
      cover_area_->queue_render();
      if (time_ >= 1.0F) {
        phase_ = Phase::Stable;
        progress_ = 1.0F;
        cover_area_->set_visible(false);
        report_shown();
      } else {
        running = true;
      }
    } else if (phase_ == Phase::Exiting) {
      // Back from where it stands, as fast as it went (the reference).
      time_ = std::max(0.0F, time_ - static_cast<float>(elapsed_ms / duration_ms_));
      progress_ = wallpaper::progress_at(time_);
      cover_area_->queue_render();
      if (time_ <= 0.0F) {
        phase_ = Phase::ExitDone;
        progress_ = 0.0F;
        if (LockScreen* screen = owner()) {
          screen->exit_finished(*this);
        }
      } else {
        running = true;
      }
    }

    const float target = step_ == lock::Step::SignIn ? 1.0F : 0.0F;
    if (step_progress_ != target) {
      const auto step = static_cast<float>(elapsed_ms / static_cast<double>(tokens::motion_popup_ms));
      step_progress_ =
          target > step_progress_ ? std::min(target, step_progress_ + step) : std::max(target, step_progress_ - step);
      apply_steps();
      running = running || step_progress_ != target;
    }

    if (!running) {
      tick_ = 0;
      return false;
    }
    return true;
  }

  void LockWindow::report_shown() {
    if (shown_reported_ || painted_clock_ != nullptr) {
      return;
    }
    const Glib::RefPtr<Gdk::FrameClock> clock = get_frame_clock();
    if (!clock) {
      return; // Not mapped yet: the map handler asks again.
    }
    painted_clock_ = GDK_FRAME_CLOCK(g_object_ref(clock->gobj()));
    after_paint_ = g_signal_connect(
        painted_clock_, "after-paint", G_CALLBACK(+[](GdkFrameClock*, gpointer data) {
          auto* self = static_cast<LockWindow*>(data);
          self->stop_waiting_for_paint();
          self->shown_reported_ = true;
          if (LockScreen* screen = self->owner()) {
            screen->window_shown(*self);
          }
        }),
        this
    );
    queue_draw();
  }

  // ---- Steps -----------------------------------------------------------------------------------

  void LockWindow::set_step(lock::Step step, bool animate) {
    if (blackout_) {
      return;
    }
    step_ = step;
    if (!animate) {
      step_progress_ = step == lock::Step::SignIn ? 1.0F : 0.0F;
      apply_steps();
    } else {
      start_ticking();
    }
    if (step == lock::Step::Cover) {
      unset_focus();
    }
  }

  // The cover rises and fades as Sign-in fades in (LOCK-03; 180 ms, DESIGN.md).
  void LockWindow::apply_steps() {
    if (lift_ == nullptr || sign_in_ == nullptr) {
      return;
    }
    const float p = step_progress_;
    lift_->set_lift(static_cast<float>(tokens::lock_cover_lift) * p);
    lift_->set_opacity(1.0 - p);
    lift_->set_visible(p < 1.0F);
    sign_in_->set_opacity(p);
    sign_in_->set_can_target(p >= 1.0F);
  }

  // ---- Content -----------------------------------------------------------------------------------

  void LockWindow::set_clock(const std::string& time, const std::string& date) {
    if (clock_ == nullptr) {
      return;
    }
    if (clock_->get_text() != time) {
      clock_->set_text(time);
    }
    if (date_->get_text() != date) {
      date_->set_text(date);
    }
  }

  void LockWindow::set_identity(const std::string& name, const Glib::RefPtr<Gdk::Texture>& photo) {
    if (name_ == nullptr || (identity_set_ && name == identity_name_ && photo == identity_photo_)) {
      return;
    }
    identity_set_ = true;
    identity_name_ = name;
    identity_photo_ = photo;
    name_->set_text(name);
    while (Gtk::Widget* child = avatar_->get_first_child()) {
      avatar_->remove(*child);
    }
    if (photo) {
      auto* picture = Gtk::make_managed<Thumbnail>(photo, tokens::lock_avatar);
      picture->set_hexpand(true);
      picture->set_vexpand(true);
      avatar_->append(*picture);
    } else {
      // LOCK-05: no photo, a user glyph.
      auto* glyph = Gtk::make_managed<Icon>(glyphs::glyph("user"), IconSize::Hero);
      glyph->set_hexpand(true);
      glyph->set_vexpand(true);
      glyph->set_halign(Gtk::Align::CENTER);
      glyph->set_valign(Gtk::Align::CENTER);
      avatar_->append(*glyph);
    }
  }

  void LockWindow::set_status(const lock::StatusLine& line) {
    if (status_ == nullptr) {
      return;
    }
    status_->set_text(line.text);
    if (line.error) {
      status_->add_css_class("error");
    } else {
      status_->remove_css_class("error");
    }
  }

  void LockWindow::set_busy(bool busy) {
    if (field_ != nullptr) {
      field_->set_sensitive(!busy);
    }
  }

  void LockWindow::set_actions(const std::vector<Action>& actions) {
    if (actions_box_ == nullptr || actions == actions_) {
      return;
    }
    actions_ = actions;
    while (Gtk::Widget* child = actions_box_->get_first_child()) {
      actions_box_->remove(*child);
    }
    for (const Action& action : actions_) {
      // Glyph and label: an icon-only button would need a tooltip (LOCK-25, point 7).
      auto* button = Gtk::make_managed<Button>(
          action.label, action.destructive ? Button::Variant::Destructive : Button::Variant::Default, action.glyph
      );
      button->set_has_tooltip(false);
      button->set_sensitive(action.sensitive);
      button->signal_clicked().connect([this, id = action.id] {
        if (LockScreen* screen = owner()) {
          screen->run_action(id);
        }
      });
      actions_box_->append(*button);
    }
    actions_box_->set_visible(!actions_.empty());
  }

  void LockWindow::shake() {
    if (field_ == nullptr) {
      return;
    }
    // Removed and added again on the next frame, so a second shake replays it.
    field_->remove_css_class("shake");
    shake_timer_.disconnect();
    shake_timer_ = Glib::signal_timeout().connect(
        [this] {
          if (field_->has_css_class("shake")) {
            field_->remove_css_class("shake");
            return false;
          }
          field_->add_css_class("shake");
          shake_timer_ = Glib::signal_timeout().connect(
              [this] {
                field_->remove_css_class("shake");
                return false;
              },
              tokens::motion_shake_ms
          );
          return false;
        },
        16
    );
  }

  // ---- The password field ------------------------------------------------------------------

  void LockWindow::set_home(bool home) {
    if (field_ == nullptr) {
      home_ = false;
      return;
    }
    if (home == home_) {
      return;
    }
    home_ = home;
    Gtk::Text& text = field_->entry();
    updating_field_ = true;
    gtk_editable_set_text(editable(text), ""); // A mirror's placeholder, or the moved text.
    updating_field_ = false;
    mirror_length_ = 0;
    text.set_editable(home_);
    text.set_can_focus(home_);
  }

  void LockWindow::set_mirror_length(int characters) {
    if (field_ == nullptr || home_ || characters == mirror_length_) {
      return;
    }
    mirror_length_ = characters;
    // Placeholder characters: only their number tells anything, as the dots do.
    updating_field_ = true;
    gtk_editable_set_text(editable(field_->entry()), std::string(static_cast<std::size_t>(characters), 'x').c_str());
    updating_field_ = false;
  }

  const char* LockWindow::password() const {
    if (field_ == nullptr || !home_) {
      return "";
    }
    return gtk_editable_get_text(editable(field_->entry()));
  }

  int LockWindow::password_length() const {
    const char* text = password();
    return text != nullptr ? static_cast<int>(g_utf8_strlen(text, -1)) : 0;
  }

  void LockWindow::clear_password() {
    if (field_ == nullptr) {
      return;
    }
    updating_field_ = true;
    gtk_editable_set_text(editable(field_->entry()), "");
    updating_field_ = false;
    mirror_length_ = 0;
  }

  void LockWindow::insert_text(const std::string& text) {
    if (field_ == nullptr || !home_) {
      return;
    }
    GtkEditable* target = editable(field_->entry());
    int position = static_cast<int>(g_utf8_strlen(gtk_editable_get_text(target), -1));
    gtk_editable_insert_text(target, text.c_str(), static_cast<int>(text.size()), &position);
    gtk_editable_set_position(target, -1);
  }

  void LockWindow::delete_last() {
    if (field_ == nullptr || !home_) {
      return;
    }
    GtkEditable* target = editable(field_->entry());
    const int length = static_cast<int>(g_utf8_strlen(gtk_editable_get_text(target), -1));
    if (length > 0) {
      gtk_editable_delete_text(target, length - 1, length);
    }
  }

  void LockWindow::take_password(LockWindow& from) {
    if (field_ == nullptr || from.field_ == nullptr || !home_) {
      return;
    }
    // Buffer to buffer: GTK copies straight into this field's locked memory.
    updating_field_ = true;
    gtk_editable_set_text(editable(field_->entry()), gtk_editable_get_text(editable(from.field_->entry())));
    updating_field_ = false;
    from.clear_password();
  }

  void LockWindow::focus_field() {
    if (field_ != nullptr && home_ && field_->get_sensitive()) {
      field_->entry().grab_focus();
      field_->entry().set_position(-1);
    }
  }

  bool LockWindow::field_has_focus() const { return field_ != nullptr && field_->entry().has_focus(); }

} // namespace shelly::ui::lock_ui
