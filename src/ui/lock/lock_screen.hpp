#pragma once

#include "compositor/backend.hpp"
#include "core/config/store.hpp"
#include "core/lock.hpp"
#include "services/account_service.hpp"
#include "services/fingerprint_service.hpp"
#include "services/lock_service.hpp"
#include "services/login_session.hpp"
#include "services/notification_service.hpp"
#include "services/pam_authenticator.hpp"
#include "services/screen_capture.hpp"
#include "services/session_service.hpp"
#include "services/time_service.hpp"
#include "services/wallpaper_service.hpp"
#include "ui/lock/lock_window.hpp"

#include <functional>
#include <gdk/gdk.h>
#include <gdkmm/enums.h>
#include <gdkmm/monitor.h>
#include <gdkmm/texture.h>
#include <map>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <string>
#include <vector>

using GtkSessionLockInstance = struct _GtkSessionLockInstance;

namespace shelly::ui::lock_ui {

  // The lock screen (§6.6, LOCK-01 to LOCK-09, LOCK-20 to LOCK-25;
  // docs/parity/lockscreen.md). It locks through gtk4-layer-shell's session-lock API, one
  // LockWindow per monitor, and decides what every window shows; the windows are views
  // that report input here.
  //
  //   lock()        capture the desktop (for the transition and blurred_desktop), then ask
  //                 the compositor; the marker in $XDG_RUNTIME_DIR exists from now on
  //   locked        the windows reveal the lock screen; DND, LockedHint, slideshow hold
  //   Enter         the password goes to shelly-pam-helper; only its success, the
  //                 fingerprint reader, the grace window or logind's Unlock unlock
  //   unlocked      everything is undone and the marker removed
  //
  // Destroying it never unlocks: a shell that exits while locked leaves the session
  // locked (LOCK-22).
  class LockScreen {
  public:
    struct Services {
      config::Store& config;
      compositor::Backend& compositor;
      services::LockService& lock;
      services::LoginSession& login;
      services::SessionService& session;
      services::NotificationService& notifications;
      services::WallpaperService& wallpaper;
      services::TimeService& time;
    };

    explicit LockScreen(Services services);
    ~LockScreen();
    LockScreen(const LockScreen&) = delete;
    LockScreen& operator=(const LockScreen&) = delete;

    // LOCK-22: a marker left by a lock Shelly did not end means the shell died while
    // locked. Locks again at once, without a transition, and calls `then` once the
    // compositor has answered, so nothing else is shown before. Without a marker (or when
    // locking cannot work) `then` runs at once. Returns whether it is relocking.
    bool relock_if_marked(std::function<void()> then);

    // ---- Reported by the windows -------------------------------------------------------
    // A key; true when it was handled here and goes no further.
    bool key_pressed(LockWindow& from, guint keyval, Gdk::ModifierType state);
    // A click, a scroll or a touch.
    void pointer_input(LockWindow& from);
    // The pointer moved `distance` pixels from where it entered the window.
    void pointer_motion(LockWindow& from, double distance);
    void field_changed(LockWindow& from);
    void field_activated(LockWindow& from);
    void window_active(LockWindow& from, bool active);
    void window_shown(LockWindow& from);
    void exit_finished(LockWindow& from);
    void window_gone(LockWindow& from);
    // The window's output got its connector name.
    void window_renamed(LockWindow& from);
    void run_action(const std::string& id);
    [[nodiscard]] bool animations() const;

  private:
    static void on_monitor(GtkSessionLockInstance* instance, GdkMonitor* monitor, gpointer data);
    static void on_locked(GtkSessionLockInstance* instance, gpointer data);
    static void on_failed(GtkSessionLockInstance* instance, gpointer data);
    static void on_unlocked(GtkSessionLockInstance* instance, gpointer data);

    // Starts a lock; why it cannot, or nothing. `instant`: no capture and no transition
    // (a relock after a crash, screens that are off).
    std::optional<std::string> lock(bool instant);
    void engage();
    void add_window(const Glib::RefPtr<Gdk::Monitor>& monitor);
    void locked();
    void ended(bool failed);
    void unlock_animated();
    void check_exit();
    void finish_unlock();
    void submit();
    void auth_done(services::PamAuthenticator::Result result);

    void write_marker();
    void remove_marker();
    void on_sleep(bool sleeping);
    void follow_sleep_delay();
    void sync_dnd();
    void check_shown();

    void apply_step(bool animate);
    void schedule_idle();
    void refresh_status();
    void refresh_clock();
    void refresh_identity();
    void refresh_actions();
    void refresh_look();
    void request_background(LockWindow& window);
    void update_mirrors();
    [[nodiscard]] Look look() const;
    [[nodiscard]] bool shows_lock_screen(const Glib::RefPtr<Gdk::Monitor>& monitor) const;
    [[nodiscard]] LockWindow* home() const;
    [[nodiscard]] bool locked_state() const;
    [[nodiscard]] static std::int64_t now_ms();
    [[nodiscard]] static std::int64_t boot_ms();

    Services s_;
    services::PamAuthenticator pam_;
    services::FingerprintService fingerprint_;
    services::AccountService account_;
    std::unique_ptr<services::ScreenCapture> capture_;
    std::filesystem::path marker_;
    bool supported_ = false;

    GtkSessionLockInstance* instance_ = nullptr;
    std::vector<LockWindow*> windows_; // Owned by GTK.
    std::map<std::string, std::shared_ptr<const lock::Image>> captures_;
    std::optional<lock::Effect> effect_;
    bool instant_ = false;
    bool relocking_ = false;        // This lock is the relock of LOCK-22.
    bool marker_was_there_ = false; // The marker predates this lock.
    std::function<void()> after_answer_;
    bool unlock_when_locked_ = false;

    lock::Steps steps_;
    lock::Grace grace_;
    std::string status_;
    bool status_error_ = false;
    bool authenticating_ = false;
    bool caps_lock_ = false;
    bool auto_dnd_ = false;
    bool hold_sleep_ = false; // The sleep delay is released once the lock shows.
    std::string photo_key_;
    Glib::RefPtr<Gdk::Texture> photo_;

    std::unique_ptr<services::TimeService::Watch> clock_watch_;
    sigc::connection idle_timer_;
    sigc::connection shown_timer_;
    sigc::connection unlock_timer_;
    sigc::connection capture_timer_;
    std::vector<sigc::connection> connections_;
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
  };

} // namespace shelly::ui::lock_ui
