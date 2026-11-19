#pragma once

#include "core/glyphs.hpp"
#include "core/lock.hpp"
#include "services/wallpaper_service.hpp"
#include "ui/components/text_field.hpp"
#include "ui/wallpaper/gl_renderer.hpp"

#include <gdkmm/monitor.h>
#include <gdkmm/texture.h>
#include <gtkmm/box.h>
#include <gtkmm/glarea.h>
#include <gtkmm/label.h>
#include <gtkmm/overlay.h>
#include <gtkmm/window.h>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::ui::lock_ui {

  class LockScreen;

  // How a lock window draws its background (LOCK-07; docs/parity/lockscreen.md, point 15).
  struct Look {
    wallpaper::FillMode fill_mode = wallpaper::FillMode::Crop;
    wallpaper_ui::GlRenderer::Color fill{0.0F, 0.0F, 0.0F, 1.0F};
    float blur = 0.5F;
    float tint_intensity = 0.3F;
    wallpaper_ui::GlRenderer::Color tint{0.0F, 0.0F, 0.0F, 1.0F};

    bool operator==(const Look&) const = default;
  };

  // A session action button on the Sign-in step (LOCK-02).
  struct Action {
    std::string id;
    std::string label;
    glyphs::Glyph glyph = glyphs::glyph("power");
    bool sensitive = true;
    bool destructive = false;

    bool operator==(const Action&) const = default;
  };

  // One output's lock surface (LOCK-01, LOCK-02, LOCK-20, ARCH-24): a GTK window that
  // gtk4-layer-shell's session-lock API makes the output's ext-session-lock surface. It is
  // a view: the LockScreen decides what it shows and hears every key, click and scroll.
  //
  //   GtkOverlay
  //   ├── background: GtkGLArea (image, blur, tint), or GTK drawing without GL
  //   ├── steps: Cover (clock, date) over Sign-in (photo, name, field, status, actions)
  //   └── cover: GtkGLArea drawing the desktop capture through the transition's mask
  //
  // A blackout window (an output not chosen in [lockscreen] monitors) is plain black.
  // GTK owns the window: the session-lock library destroys it when the lock ends or the
  // output goes, so it is created managed and reports its end to the LockScreen. Nothing
  // on it has a tooltip, popover or menu (LOCK-25).
  class LockWindow : public Gtk::Window {
  public:
    LockWindow(LockScreen& controller, const Glib::RefPtr<Gdk::Monitor>& monitor, bool blackout);
    ~LockWindow() override;
    LockWindow(const LockWindow&) = delete;
    LockWindow& operator=(const LockWindow&) = delete;

    // The LockScreen lets go: nothing is reported to it any more (the lock ended, or the
    // shell is exiting and leaves the session locked).
    void detach() { detached_ = true; }

    [[nodiscard]] const Glib::RefPtr<Gdk::Monitor>& monitor() const { return monitor_; }
    [[nodiscard]] const std::string& connector() const { return connector_; }
    [[nodiscard]] bool blackout() const { return blackout_; }

    // ---- Background ----------------------------------------------------------------------
    void set_look(const Look& look);
    // The image under everything: a wallpaper, or the desktop capture (blurred_desktop).
    void set_image(services::WallpaperService::ImagePtr image);
    void set_capture_image(std::shared_ptr<const lock::Image> capture);

    // ---- Transitions (LOCK-07) -------------------------------------------------------------
    // The desktop as it was and the effect to reveal the lock screen with; without either,
    // the window locks and unlocks at once. Call before the window is shown.
    void
    set_transition(std::shared_ptr<const lock::Image> capture, std::optional<lock::Effect> effect, double duration_ms);
    void begin_enter();
    void begin_exit();
    // Not in the middle of the enter animation: input counts.
    [[nodiscard]] bool input_ready() const;
    [[nodiscard]] bool exit_done() const { return phase_ == Phase::ExitDone; }
    // A frame of the revealed lock screen has been painted (point 18).
    [[nodiscard]] bool shown() const { return shown_reported_; }

    // ---- Content -------------------------------------------------------------------------
    void set_step(lock::Step step, bool animate);
    void set_clock(const std::string& time, const std::string& date);
    void set_identity(const std::string& name, const Glib::RefPtr<Gdk::Texture>& photo);
    void set_status(const lock::StatusLine& line);
    // While a password is checked the field takes no input.
    void set_busy(bool busy);
    void set_actions(const std::vector<Action>& actions);
    // LOCK-06: a wrong password shakes the field.
    void shake();

    // ---- The password field (LOCK-23) ---------------------------------------------------
    // The home window holds the real text; the others mirror its length with placeholder
    // characters, never the password (docs/parity/lockscreen.md, point 12).
    void set_home(bool home);
    [[nodiscard]] bool home() const { return home_; }
    void set_mirror_length(int characters);
    // The text, read in place from GTK's locked buffer; never copied here.
    [[nodiscard]] const char* password() const;
    [[nodiscard]] int password_length() const;
    void clear_password();
    void insert_text(const std::string& text);
    void delete_last();
    // Moves the text of `from` here, buffer to buffer, and empties `from`.
    void take_password(LockWindow& from);
    void focus_field();
    [[nodiscard]] bool field_has_focus() const;

  private:
    enum class Phase { None, Cover, Entering, Stable, Exiting, ExitDone };
    class SoftBackground;
    class LiftBin;

    void build_content();
    void connect_input();
    void start_ticking();
    bool on_tick(const Glib::RefPtr<Gdk::FrameClock>& clock);
    void apply_steps();
    void report_shown();
    void stop_waiting_for_paint();

    void on_background_realize();
    void on_background_unrealize();
    bool on_background_render(const Glib::RefPtr<Gdk::GLContext>& context);
    void on_cover_realize();
    void on_cover_unrealize();
    bool on_cover_render(const Glib::RefPtr<Gdk::GLContext>& context);
    void use_software();

    // Null once detached.
    [[nodiscard]] LockScreen* owner() const { return detached_ ? nullptr : &owner_; }

    LockScreen& owner_;
    bool detached_ = false;
    Glib::RefPtr<Gdk::Monitor> monitor_;
    std::string connector_;
    bool blackout_;

    // Managed, like the window: GTK takes the whole tree down when the library destroys it.
    Gtk::Overlay* overlay_ = nullptr;
    Gtk::GLArea* background_ = nullptr;
    SoftBackground* soft_ = nullptr;
    Gtk::GLArea* cover_area_ = nullptr;
    wallpaper_ui::GlRenderer background_gl_;
    wallpaper_ui::GlRenderer cover_gl_;
    bool software_ = false;
    bool dirty_ = true; // The blurred background must be drawn again.

    Look look_;
    services::WallpaperService::ImagePtr image_;          // A wallpaper, until uploaded.
    std::shared_ptr<const lock::Image> capture_image_;    // The desktop as background.
    wallpaper_ui::GlRenderer::Texture image_texture_;     // In the background's context.
    Glib::RefPtr<Gdk::Texture> soft_texture_;             // Without GL.
    std::shared_ptr<const lock::Image> transition_image_; // The desktop to cover with.
    wallpaper_ui::GlRenderer::Texture cover_texture_;     // In the cover's context.
    std::optional<lock::Effect> effect_;
    double duration_ms_ = 1500.0;
    Phase phase_ = Phase::None;
    float progress_ = 1.0F; // Transition: 0 shows the desktop, 1 the lock screen.
    float time_ = 1.0F;     // The same, linear, before the easing.

    // Steps.
    LiftBin* lift_ = nullptr;
    Gtk::Box* cover_box_ = nullptr;
    Gtk::Box* sign_in_ = nullptr;
    Gtk::Label* clock_ = nullptr;
    Gtk::Label* date_ = nullptr;
    Gtk::Box* avatar_ = nullptr;
    Gtk::Label* name_ = nullptr;
    TextField* field_ = nullptr;
    Gtk::Label* status_ = nullptr;
    Gtk::Box* actions_box_ = nullptr;
    std::vector<Action> actions_;
    std::string identity_name_;
    Glib::RefPtr<Gdk::Texture> identity_photo_;
    bool identity_set_ = false;
    lock::Step step_ = lock::Step::Cover;
    float step_progress_ = 0.0F; // 0 Cover, 1 Sign-in.
    bool home_ = false;
    int mirror_length_ = 0;
    bool updating_field_ = false;

    guint tick_ = 0;
    std::int64_t last_frame_ = 0;
    bool shown_reported_ = false;
    GdkFrameClock* painted_clock_ = nullptr; // Waiting for its "after-paint" (point 18).
    gulong after_paint_ = 0;
    sigc::connection shake_timer_;
    double enter_x_ = -1.0;
    double enter_y_ = -1.0;
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
  };

} // namespace shelly::ui::lock_ui
