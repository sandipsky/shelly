// The lock and unlock sequence, the transition choice, the grace window, the status rules
// and the sleep handling follow Noctalia v5.5.0 (src/shell/lockscreen/lock_screen.cpp,
// src/app/application_services.cpp, application_ui.cpp). Copyright (c) 2026 noctalia-dev.
// MIT licence; see THIRD_PARTY_NOTICES.md.

#include "ui/lock/lock_screen.hpp"

#include "core/color.hpp"
#include "core/log.hpp"
#include "core/paths.hpp"
#include "core/time_format.hpp"
#include "core/tokens.hpp"
#include "ui/lock/session_lock_api.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <gdk/wayland/gdkwayland.h>
#include <gdkmm/display.h>
#include <gdkmm/memorytexture.h>
#include <gdkmm/seat.h>
#include <glibmm/main.h>
#include <glibmm/miscutils.h>
#include <gtkmm/settings.h>
#include <random>
#include <unistd.h>

namespace shelly::ui::lock_ui {

  namespace {

    constexpr log::Domain kLog{"lockscreen"};

    // The reference's limit for capturing every output before the lock (500 ms).
    constexpr unsigned kCaptureDeadlineMs = 500;
    // Point 3: two frames for hidden toasts, OSD and panels to leave the screen first.
    constexpr unsigned kCaptureSettleMs = 50;
    // The reference's margins: the shown frame may take the transition plus 3 s; the
    // unlock animation its length plus 1 s.
    constexpr unsigned kShownGraceMs = 3000;
    constexpr unsigned kUnlockGraceMs = 1000;
    // LOCK-01: the clock and the date under it. Both are the lock screen's own; the bar
    // clock's format does not reach here (D267).
    constexpr const char* kTimeFormat = "%H:%M";
    constexpr const char* kDateFormat = "%A, %B %-d";

    float uniform(float low, float high) {
      static std::mt19937 engine{std::random_device{}()};
      std::uniform_real_distribution<float> distribution(low, high);
      return distribution(engine);
    }

    wallpaper_ui::GlRenderer::Color color_of(const std::string& spec) {
      const std::optional<Rgba> color = spec.starts_with('#') ? parse_hex_color(spec) : tokens::color_for_role(spec);
      const Rgba value = color.value_or(tokens::color_for_role("surface").value_or(Rgba{}));
      return {value.r / 255.0F, value.g / 255.0F, value.b / 255.0F, 1.0F};
    }

    std::vector<Glib::RefPtr<Gdk::Monitor>> all_monitors() {
      std::vector<Glib::RefPtr<Gdk::Monitor>> out;
      if (const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default()) {
        const Glib::RefPtr<Gio::ListModel> list = display->get_monitors();
        for (guint i = 0; i < list->get_n_items(); ++i) {
          if (auto monitor = std::dynamic_pointer_cast<Gdk::Monitor>(list->get_object(i))) {
            out.push_back(monitor);
          }
        }
      }
      return out;
    }

    lock::Output output_of(const Glib::RefPtr<Gdk::Monitor>& monitor) {
      return {
          monitor->get_connector().raw(),
          (monitor->get_description() + " " + monitor->get_manufacturer() + " " + monitor->get_model()).raw()
      };
    }

    // A printable key as text, or nothing (LOCK-03: it goes into the field).
    std::optional<std::string> printable(guint keyval, Gdk::ModifierType state) {
      constexpr auto kCommand = Gdk::ModifierType::CONTROL_MASK
          | Gdk::ModifierType::ALT_MASK
          | Gdk::ModifierType::SUPER_MASK
          | Gdk::ModifierType::META_MASK;
      if ((state & kCommand) != Gdk::ModifierType{}) {
        return std::nullopt;
      }
      const gunichar character = gdk_keyval_to_unicode(keyval);
      if (character == 0 || g_unichar_isprint(character) == FALSE) {
        return std::nullopt;
      }
      char buffer[8] = {};
      const int length = g_unichar_to_utf8(character, buffer);
      return std::string(buffer, static_cast<std::size_t>(length));
    }

  } // namespace

  LockScreen::LockScreen(Services services)
      : s_(services), pam_(services::PamAuthenticator::find_helper()),
        marker_(lock::marker_path(paths::runtime_dir())) {
    GdkDisplay* display = gdk_display_get_default();
    const bool wayland = display != nullptr && GDK_IS_WAYLAND_DISPLAY(display);
    capture_ =
        std::make_unique<services::ScreenCapture>(wayland ? gdk_wayland_display_get_wl_display(display) : nullptr);
    // LOCK-20: one roundtrip, once, at start-up.
    supported_ = wayland && gtk_session_lock_is_supported() != FALSE;
    if (!supported_) {
      kLog.warning("this compositor does not offer ext-session-lock-v1; locking is unavailable");
    }
    if (marker_.empty()) {
      kLog.warning("XDG_RUNTIME_DIR is not set: no lock marker, so a crash while locked cannot relock (LOCK-22)");
    }
    s_.lock.set_supported(supported_);
    // LOCK-07: no transition while the screens are off (PWR-17).
    s_.lock.set_locker([this](bool instant) { return lock(instant); });

    fingerprint_.set_authenticated([this] {
      if (locked_state()) {
        kLog.info("fingerprint accepted");
        status_ = std::string{lock::kUnlocked};
        status_error_ = false;
        refresh_status();
        unlock_animated();
      }
    });
    fingerprint_.set_status([this](const std::string& message, bool error) {
      // A fingerprint prompt never replaces a password being typed.
      if (!locked_state() || authenticating_ || (home() != nullptr && home()->password_length() > 0)) {
        return;
      }
      status_ = message;
      status_error_ = error && !message.empty();
      refresh_status();
    });
    connections_.push_back(account_.signal_changed().connect([this] { refresh_identity(); }));

    // LOCK-07, LOCK-09: logind's Lock and Unlock for this session.
    connections_.push_back(s_.login.signal_lock().connect([this] {
      if (const std::optional<std::string> reason = s_.lock.lock()) {
        kLog.info("logind asked to lock, but: {}", *reason);
      }
    }));
    connections_.push_back(s_.login.signal_unlock().connect([this] {
      // docs/parity/lockscreen.md, point 10: logind speaks for an authorised caller.
      if (locked_state()) {
        status_ = std::string{lock::kUnlocked};
        status_error_ = false;
        refresh_status();
        unlock_animated();
      } else if (s_.lock.state() == services::LockService::State::Locking) {
        unlock_when_locked_ = true;
      }
    }));
    connections_.push_back(s_.login.signal_prepare_for_sleep().connect([this](bool sleeping) { on_sleep(sleeping); }));

    for (const char* key : {"lockscreen.enabled", "lockscreen.lock_before_suspend"}) {
      connections_.push_back(s_.config.connect(key, [this] { follow_sleep_delay(); }));
    }
    follow_sleep_delay();
    connections_.push_back(s_.config.connect("lockscreen.dnd", [this] { sync_dnd(); }));
    for (const char* key :
         {"lockscreen.blur_intensity", "lockscreen.tint_intensity", "lockscreen.tint_color", "wallpaper.fill_mode",
          "wallpaper.fill_color"}) {
      connections_.push_back(s_.config.connect(key, [this] { refresh_look(); }));
    }
    for (const char* key : {"lockscreen.wallpaper", "lockscreen.blurred_desktop", "wallpaper.enabled"}) {
      connections_.push_back(s_.config.connect(key, [this] {
        for (LockWindow* window : windows_) {
          request_background(*window);
        }
      }));
    }
    // The background follows the desktop wallpaper while locked, unless it has its own; at
    // start-up (a relock) the remembered wallpapers may arrive after the lock.
    const auto follow_wallpaper = [this] {
      if (s_.config.snapshot().get_string("lockscreen.wallpaper").empty()) {
        for (LockWindow* window : windows_) {
          request_background(*window);
        }
      }
    };
    connections_.push_back(s_.wallpaper.signal_selection_changed().connect(follow_wallpaper));
    connections_.push_back(s_.wallpaper.signal_ready().connect(follow_wallpaper));
    for (const char* key :
         {"widget.session.actions", "widget.session.hidden_actions", "widget.clock.timezone"}) {
      connections_.push_back(s_.config.connect(key, [this] {
        refresh_actions();
        refresh_clock();
      }));
    }
    connections_.push_back(s_.session.signal_changed().connect([this] { refresh_actions(); }));

    // Caps Lock from GDK's keyboard: no polling (point 21).
    if (const Glib::RefPtr<Gdk::Display> gdk = Gdk::Display::get_default()) {
      if (const Glib::RefPtr<Gdk::Seat> seat = gdk->get_default_seat()) {
        if (const Glib::RefPtr<Gdk::Device> keyboard = seat->get_keyboard()) {
          caps_lock_ = keyboard->get_caps_lock_state();
          connections_.push_back(keyboard->property_caps_lock_state().signal_changed().connect([this, keyboard] {
            caps_lock_ = keyboard->get_caps_lock_state();
            refresh_status();
          }));
        }
      }
    }
  }

  LockScreen::~LockScreen() {
    alive_.reset();
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    for (sigc::connection* timer : {&idle_timer_, &shown_timer_, &unlock_timer_, &capture_timer_}) {
      timer->disconnect();
    }
    s_.lock.set_locker({});
    // LOCK-22: never unlocked here. A lock that is held stays with the compositor when the
    // process ends; the instance is left as it is.
    if (instance_ != nullptr) {
      g_signal_handlers_disconnect_by_data(instance_, this);
    }
    for (LockWindow* window : windows_) {
      window->detach();
    }
    windows_.clear();
  }

  // ---- Marker (LOCK-22) ------------------------------------------------------------------------

  void LockScreen::write_marker() {
    if (marker_.empty()) {
      return;
    }
    // On tmpfs; it must exist before the shell can die holding a lock (point 11).
    const int fd = ::open(marker_.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) {
      kLog.warning("cannot write the lock marker {}: {}", marker_.string(), std::strerror(errno));
      return;
    }
    ::close(fd);
  }

  void LockScreen::remove_marker() {
    if (!marker_.empty() && ::unlink(marker_.c_str()) != 0 && errno != ENOENT) {
      kLog.warning("cannot remove the lock marker {}: {}", marker_.string(), std::strerror(errno));
    }
  }

  bool LockScreen::relock_if_marked(std::function<void()> then) {
    std::error_code error;
    if (marker_.empty() || !std::filesystem::exists(marker_, error)) {
      then();
      return false;
    }
    if (const std::optional<std::string> reason = s_.lock.unavailable_reason()) {
      kLog.warning("a lock marker is left from a crash, but locking is not possible: {}", *reason);
      remove_marker();
      then();
      return false;
    }
    kLog.info("Shelly stopped while the session was locked; locking again (LOCK-22)");
    relocking_ = true;
    after_answer_ = std::move(then);
    if (const std::optional<std::string> reason = lock(true)) {
      kLog.warning("cannot lock again: {}", *reason);
      relocking_ = false;
      std::function<void()> next = std::move(after_answer_);
      after_answer_ = nullptr;
      next();
      return false;
    }
    return true;
  }

  // ---- Locking ------------------------------------------------------------------------------

  bool LockScreen::animations() const {
    const Glib::RefPtr<Gtk::Settings> settings = Gtk::Settings::get_default();
    return !settings || settings->property_gtk_enable_animations().get_value();
  }

  bool LockScreen::locked_state() const { return s_.lock.state() == services::LockService::State::Locked; }

  std::int64_t LockScreen::now_ms() { return g_get_monotonic_time() / 1000; }

  std::int64_t LockScreen::boot_ms() {
    timespec ts{};
    clock_gettime(CLOCK_BOOTTIME, &ts);
    return static_cast<std::int64_t>(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
  }

  bool LockScreen::shows_lock_screen(const Glib::RefPtr<Gdk::Monitor>& monitor) const {
    std::vector<lock::Output> present;
    for (const Glib::RefPtr<Gdk::Monitor>& candidate : all_monitors()) {
      present.push_back(output_of(candidate));
    }
    return lock::shows_lock_screen(s_.config.snapshot().get_list("lockscreen.monitors"), present, output_of(monitor));
  }

  std::optional<std::string> LockScreen::lock(bool instant) {
    if (s_.lock.active() || instance_ != nullptr) {
      return std::nullopt;
    }
    std::error_code error;
    marker_was_there_ = !marker_.empty() && std::filesystem::exists(marker_, error);
    write_marker();
    s_.lock.set_state(services::LockService::State::Locking); // Toasts, OSD and panels go.
    s_.wallpaper.set_held(true);
    grace_.start(boot_ms());
    unlock_when_locked_ = false;
    instant_ = instant;
    captures_.clear();

    // The effect: none when instant, with GTK's animations off, with an empty pool, or
    // without screencopy (the reference needs a capture to transition from).
    const config::Snapshot& s = s_.config.snapshot();
    effect_.reset();
    if (!instant && animations() && capture_->available()) {
      std::vector<wallpaper::Transition> pool;
      for (const std::string& name : s.get_list("lockscreen.transition")) {
        if (const std::optional<wallpaper::Transition> transition = wallpaper::transition_from(name)) {
          pool.push_back(*transition);
        }
      }
      effect_ = lock::choose_effect(pool, static_cast<float>(s.get_number("lockscreen.edge_smoothness")), uniform);
    }
    const bool desktop = s.get_bool("lockscreen.blurred_desktop");
    if ((!effect_ && !desktop) || instant || !capture_->available()) {
      engage();
      return std::nullopt;
    }

    // Capture every output that will show the lock screen, then lock (point 2).
    capture_timer_ = Glib::signal_timeout().connect(
        [this] {
          std::vector<Glib::RefPtr<Gdk::Monitor>> targets;
          for (const Glib::RefPtr<Gdk::Monitor>& monitor : all_monitors()) {
            if (shows_lock_screen(monitor) && !monitor->get_connector().empty()) {
              targets.push_back(monitor);
            }
          }
          auto remaining = std::make_shared<std::size_t>(targets.size());
          auto done = std::make_shared<bool>(false);
          const auto finish = [this, done, count = targets.size()] {
            if (!*done) {
              *done = true;
              kLog.debug("captured {} of {} outputs", captures_.size(), count);
              capture_timer_.disconnect();
              capture_->cancel_all();
              engage();
            }
          };
          if (targets.empty()) {
            finish();
            return false;
          }
          const std::vector<compositor::Output>& heads = s_.compositor.outputs();
          for (const Glib::RefPtr<Gdk::Monitor>& monitor : targets) {
            const std::string connector = monitor->get_connector().raw();
            int transform = 0;
            if (const auto head = std::ranges::find(heads, connector, &compositor::Output::name); head != heads.end()) {
              transform = head->transform;
            }
            Gdk::Rectangle area;
            monitor->get_geometry(area);
            capture_->capture(
                gdk_wayland_monitor_get_wl_output(monitor->gobj()), transform, area.get_width(), area.get_height(),
                [this, connector, remaining, finish](services::ScreenCapture::Image image) {
                  if (image) {
                    captures_[connector] = std::move(image);
                  }
                  if (--*remaining == 0) {
                    finish();
                  }
                }
            );
          }
          capture_timer_ = Glib::signal_timeout().connect(
              [this, finish] {
                kLog.debug("not every output was captured in time; locking with what there is");
                finish();
                return false;
              },
              kCaptureDeadlineMs
          );
          return false;
        },
        kCaptureSettleMs
    );
    return std::nullopt;
  }

  void LockScreen::engage() {
    // A new instance for every lock: one that failed once cannot lock again (point 1).
    instance_ = gtk_session_lock_instance_new();
    g_signal_connect(instance_, "monitor", G_CALLBACK(&LockScreen::on_monitor), this);
    g_signal_connect(instance_, "locked", G_CALLBACK(&LockScreen::on_locked), this);
    g_signal_connect(instance_, "failed", G_CALLBACK(&LockScreen::on_failed), this);
    g_signal_connect(instance_, "unlocked", G_CALLBACK(&LockScreen::on_unlocked), this);
    steps_.reset();
    status_.clear();
    status_error_ = false;
    authenticating_ = false;
    kLog.info("locking the session");
    // ::monitor fires for every monitor before this returns; ::failed may too.
    gtk_session_lock_instance_lock(instance_);
  }

  void LockScreen::on_monitor(GtkSessionLockInstance*, GdkMonitor* monitor, gpointer data) {
    auto* self = static_cast<LockScreen*>(data);
    self->add_window(Glib::wrap(monitor, true));
  }

  void LockScreen::on_locked(GtkSessionLockInstance*, gpointer data) { static_cast<LockScreen*>(data)->locked(); }

  void LockScreen::on_failed(GtkSessionLockInstance*, gpointer data) {
    kLog.warning("the compositor refused to lock the session");
    static_cast<LockScreen*>(data)->ended(true);
  }

  void LockScreen::on_unlocked(GtkSessionLockInstance*, gpointer data) {
    kLog.info("the session is unlocked");
    static_cast<LockScreen*>(data)->ended(false);
  }

  void LockScreen::add_window(const Glib::RefPtr<Gdk::Monitor>& monitor) {
    const bool blackout = !shows_lock_screen(monitor);
    auto* window = Gtk::make_managed<LockWindow>(*this, monitor, blackout);
    window->set_look(look());
    const std::string connector = monitor->get_connector().raw();
    const auto capture = captures_.find(connector);
    if (!blackout && effect_ && capture != captures_.end()) {
      lock::Effect effect = *effect_;
      Gdk::Rectangle area;
      monitor->get_geometry(area);
      effect.params.aspect_ratio =
          area.get_height() > 0 ? static_cast<float>(area.get_width()) / static_cast<float>(area.get_height()) : 1.777F;
      window->set_transition(
          capture->second, effect, s_.config.snapshot().get_number("lockscreen.transition_duration")
      );
      kLog.debug("lock window on {}: {}", connector, wallpaper::transition_name(effect.transition));
    } else {
      kLog.debug("lock window on {}{}", connector, blackout ? ": black" : "");
    }
    windows_.push_back(window);
    if (!blackout) {
      request_background(*window);
      window->set_identity(account_.display_name(), photo_);
      window->set_actions({});
      window->set_step(steps_.step(), false);
      if (home() == nullptr || home() == window) {
        window->set_home(true);
      } else {
        window->set_mirror_length(home()->password_length());
      }
    }
    refresh_actions();
    refresh_clock();
    refresh_status();
    window->set_busy(authenticating_);
    gtk_session_lock_instance_assign_window_to_monitor(instance_, window->gobj(), monitor->gobj());
    window->present();
    if (locked_state()) {
      // A monitor plugged in while locked shows the lock screen at once.
      window->begin_enter();
    }
  }

  void LockScreen::locked() {
    if (instance_ == nullptr) {
      return;
    }
    kLog.info("the session is locked");
    s_.lock.set_state(services::LockService::State::Locked);
    s_.login.set_locked_hint(true);
    sync_dnd();
    if (!clock_watch_) {
      clock_watch_ = s_.time.watch([this] { refresh_clock(); });
    }
    refresh_clock();
    refresh_identity();
    refresh_actions();
    refresh_status();
    for (LockWindow* window : windows_) {
      window->begin_enter();
    }
    if (s_.config.snapshot().get_bool("lockscreen.fingerprint")) {
      fingerprint_.start();
    }
    // The lock counts as shown at the latest after the transition and 3 s (point 18).
    const double duration = effect_ ? s_.config.snapshot().get_number("lockscreen.transition_duration") : 0.0;
    shown_timer_ = Glib::signal_timeout().connect(
        [this] {
          if (locked_state() && !s_.lock.shown()) {
            kLog.warning("the lock screen did not report its first frame in time");
            s_.lock.set_shown(true);
            if (hold_sleep_) {
              hold_sleep_ = false;
              s_.login.release_sleep_delay();
            }
          }
          return false;
        },
        static_cast<unsigned>(std::ceil(duration)) + kShownGraceMs
    );
    check_shown();
    if (unlock_when_locked_) {
      unlock_when_locked_ = false;
      unlock_animated();
    }
  }

  // The lock ended: refused by the compositor, or unlocked (by us or by it).
  void LockScreen::ended(bool failed) {
    const bool was_locked = s_.lock.state() == services::LockService::State::Locked
        || s_.lock.state() == services::LockService::State::Unlocking;
    for (sigc::connection* timer : {&idle_timer_, &shown_timer_, &unlock_timer_, &capture_timer_}) {
      timer->disconnect();
    }
    pam_.cancel();
    fingerprint_.stop();
    capture_->cancel_all();
    clock_watch_.reset();
    // The library destroys the windows right after this signal.
    for (LockWindow* window : windows_) {
      window->clear_password();
      window->detach();
    }
    windows_.clear();
    captures_.clear();
    effect_.reset();
    authenticating_ = false;
    status_.clear();
    status_error_ = false;
    grace_.revoke();
    if (!failed || !marker_was_there_) {
      remove_marker(); // A refused relock keeps the marker of the lock it could not take over.
    }
    if (was_locked) {
      s_.login.set_locked_hint(false);
    }
    if (hold_sleep_) {
      hold_sleep_ = false;
      s_.login.release_sleep_delay();
    }
    // The library emits its signal before it lets go of the lock, and it turns any surface
    // made before then into a stub that never shows. So the end is reported, and toasts,
    // bars and wallpapers come back, from the main loop once it has (point 11).
    if (GtkSessionLockInstance* instance = std::exchange(instance_, nullptr)) {
      g_signal_handlers_disconnect_by_data(instance, this);
      Glib::signal_idle().connect_once([this, instance, alive = std::weak_ptr<int>(alive_)] {
        g_object_unref(instance);
        if (alive.expired()) {
          return;
        }
        s_.lock.set_state(services::LockService::State::Unlocked);
        sync_dnd();
        s_.wallpaper.set_held(false);
        relocking_ = false;
        if (after_answer_) {
          std::function<void()> next = std::move(after_answer_);
          after_answer_ = nullptr;
          next();
        }
      });
    }
  }

  void LockScreen::unlock_animated() {
    if (!locked_state()) {
      return;
    }
    s_.lock.set_state(services::LockService::State::Unlocking);
    grace_.revoke();
    pam_.cancel();
    fingerprint_.stop();
    idle_timer_.disconnect();
    for (LockWindow* window : windows_) {
      window->set_busy(true);
      window->begin_exit();
    }
    const double duration = effect_ ? s_.config.snapshot().get_number("lockscreen.transition_duration") : 0.0;
    unlock_timer_ = Glib::signal_timeout().connect(
        [this] {
          kLog.warning("the unlock animation did not finish in time");
          finish_unlock();
          return false;
        },
        static_cast<unsigned>(std::ceil(duration)) + kUnlockGraceMs
    );
    check_exit();
  }

  void LockScreen::exit_finished(LockWindow&) { check_exit(); }

  // Unlocks once every window has played its unlock animation.
  void LockScreen::check_exit() {
    if (s_.lock.state() != services::LockService::State::Unlocking) {
      return;
    }
    if (std::ranges::all_of(windows_, [](const LockWindow* window) { return window->exit_done(); })) {
      // Not from inside a window's own tick.
      Glib::signal_idle().connect_once([this, alive = std::weak_ptr<int>(alive_)] {
        if (!alive.expired()) {
          finish_unlock();
        }
      });
    }
  }

  void LockScreen::finish_unlock() {
    unlock_timer_.disconnect();
    if (instance_ != nullptr && s_.lock.state() == services::LockService::State::Unlocking) {
      kLog.info("unlocking the session");
      gtk_session_lock_instance_unlock(instance_); // ::unlocked → ended().
    }
  }

  // ---- Input ------------------------------------------------------------------------------------

  LockWindow* LockScreen::home() const {
    for (LockWindow* window : windows_) {
      if (window->home()) {
        return window;
      }
    }
    return nullptr;
  }

  bool LockScreen::key_pressed(LockWindow& from, guint keyval, Gdk::ModifierType state) {
    if (!locked_state()) {
      return true; // Locking or unlocking: keys go nowhere.
    }
    const std::int64_t seconds = s_.config.snapshot().get_int("lockscreen.grace_period_seconds");
    if (grace_.active(boot_ms(), seconds)) {
      kLog.info("unlocking within the grace period");
      unlock_animated();
      return true;
    }
    if (!std::ranges::all_of(windows_, [](const LockWindow* window) { return window->input_ready(); })) {
      return true; // The lock screen is still being revealed.
    }
    LockWindow* field = home();
    if (field == nullptr) {
      return true;
    }
    const std::int64_t now = now_ms();
    if (keyval == GDK_KEY_Escape) {
      switch (steps_.escape(field->password_length() == 0, now)) {
      case lock::Steps::Escape::ClearField:
        field->clear_password();
        status_ = std::string{lock::kPasswordCleared};
        status_error_ = false;
        update_mirrors();
        refresh_status();
        break;
      case lock::Steps::Escape::ToCover:
        apply_step(true);
        break;
      case lock::Steps::Escape::Nothing:
        break;
      }
      schedule_idle();
      return true;
    }
    const bool lifted = steps_.activity(now);
    schedule_idle();
    if (lifted) {
      apply_step(true);
    }
    if (authenticating_) {
      return true;
    }
    const std::optional<std::string> text = printable(keyval, state);
    const bool enter = keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter || keyval == GDK_KEY_ISO_Enter;
    if (&from != field || lifted || (text && !field->field_has_focus())) {
      // The key goes to the field wherever it was typed (point 12); the one that lifted
      // the cover too (LOCK-03).
      if (text) {
        field->insert_text(*text);
        field->focus_field();
      } else if (keyval == GDK_KEY_BackSpace && &from != field) {
        field->delete_last();
      } else if (enter && &from != field) {
        submit();
      }
      return true;
    }
    return false; // Typed into the field itself: GTK handles it.
  }

  void LockScreen::pointer_input(LockWindow&) {
    if (!locked_state()) {
      return;
    }
    if (grace_.active(boot_ms(), s_.config.snapshot().get_int("lockscreen.grace_period_seconds"))) {
      kLog.info("unlocking within the grace period");
      unlock_animated();
      return;
    }
    if (!std::ranges::all_of(windows_, [](const LockWindow* window) { return window->input_ready(); })) {
      return;
    }
    if (steps_.activity(now_ms())) {
      apply_step(true);
    }
    schedule_idle();
  }

  void LockScreen::pointer_motion(LockWindow&, double distance) {
    if (!locked_state()) {
      return;
    }
    if (distance > lock::kGraceMoveDistance
        && grace_.active(boot_ms(), s_.config.snapshot().get_int("lockscreen.grace_period_seconds"))) {
      kLog.info("unlocking within the grace period");
      unlock_animated();
      return;
    }
    if (steps_.step() == lock::Step::SignIn) {
      steps_.activity(now_ms()); // Keeps Sign-in up; does not lift the cover.
      schedule_idle();
    }
  }

  void LockScreen::field_changed(LockWindow& from) {
    if (&from != home()) {
      return;
    }
    if (!authenticating_ && (!status_.empty() || status_error_)) {
      status_.clear();
      status_error_ = false;
      refresh_status();
    }
    update_mirrors();
  }

  void LockScreen::field_activated(LockWindow&) { submit(); }

  void LockScreen::window_active(LockWindow& from, bool active) {
    if (!active || from.blackout() || from.home()) {
      return;
    }
    // Keyboard focus moved to another lock window: the text moves with it (point 12).
    LockWindow* old = home();
    from.set_home(true);
    if (old != nullptr) {
      from.take_password(*old);
      old->set_home(false);
    }
    update_mirrors();
    if (steps_.step() == lock::Step::SignIn) {
      from.focus_field();
    }
  }

  void LockScreen::window_gone(LockWindow& from) {
    const bool was_home = from.home();
    std::erase(windows_, &from);
    if (was_home) {
      // Its text went with it; another window takes over with an empty field.
      for (LockWindow* window : windows_) {
        if (!window->blackout()) {
          window->set_home(true);
          break;
        }
      }
      update_mirrors();
    }
    check_shown();
    check_exit();
  }

  void LockScreen::window_shown(LockWindow&) { check_shown(); }

  void LockScreen::window_renamed(LockWindow& from) {
    kLog.debug("lock window on {}", from.connector());
    request_background(from);
  }

  void LockScreen::check_shown() {
    if (!locked_state() || s_.lock.shown()) {
      return;
    }
    // Every window has painted its revealed lock screen. Nothing to show on (no monitor at
    // all) counts as shown, as in the reference.
    if (!std::ranges::all_of(windows_, [](const LockWindow* window) { return window->shown(); })) {
      return;
    }
    s_.lock.set_shown(true);
    shown_timer_.disconnect();
    if (hold_sleep_) {
      hold_sleep_ = false;
      s_.login.release_sleep_delay();
    }
  }

  void LockScreen::run_action(const std::string& id) {
    if (const std::optional<services::SessionAction> action = services::session_action_from_id(id)) {
      s_.session.run(*action);
    }
  }

  // ---- Authentication (LOCK-06, LOCK-21, LOCK-23) ------------------------------------------

  void LockScreen::submit() {
    LockWindow* field = home();
    if (!locked_state() || authenticating_ || field == nullptr) {
      return;
    }
    const char* text = field->password();
    const std::string_view password = text != nullptr ? std::string_view{text} : std::string_view{};
    if (password.empty() && !s_.config.snapshot().get_bool("lockscreen.allow_empty_password")) {
      return;
    }
    fingerprint_.stop();
    authenticating_ = true;
    steps_.set_busy(true, now_ms());
    idle_timer_.disconnect();
    // The helper gets the text straight from GTK's buffer; then the field is emptied.
    const bool started =
        pam_.start(password, [this](services::PamAuthenticator::Result result) { auth_done(std::move(result)); });
    field->clear_password();
    update_mirrors();
    if (!started) {
      authenticating_ = false;
      steps_.set_busy(false, now_ms());
      return;
    }
    status_.clear();
    status_error_ = false;
    for (LockWindow* window : windows_) {
      window->set_busy(true);
    }
    refresh_status();
  }

  void LockScreen::auth_done(services::PamAuthenticator::Result result) {
    authenticating_ = false;
    steps_.set_busy(false, now_ms());
    if (!locked_state()) {
      return;
    }
    if (result.success) {
      kLog.info("password accepted");
      status_ = std::string{lock::kUnlocked};
      status_error_ = false;
      refresh_status();
      unlock_animated();
      return;
    }
    status_ = result.message;
    status_error_ = true;
    for (LockWindow* window : windows_) {
      window->set_busy(false);
      window->shake();
    }
    if (LockWindow* field = home()) {
      field->focus_field();
    }
    refresh_status();
    schedule_idle();
    if (s_.config.snapshot().get_bool("lockscreen.fingerprint")) {
      fingerprint_.start();
    }
  }

  // ---- Steps (LOCK-03, LOCK-04) ------------------------------------------------------------

  void LockScreen::apply_step(bool animate) {
    const bool motion = animate && animations();
    if (steps_.step() == lock::Step::Cover) {
      // LOCK-04, point 4: back on the cover, nothing typed stays behind.
      if (LockWindow* field = home()) {
        field->clear_password();
      }
      update_mirrors();
    }
    for (LockWindow* window : windows_) {
      window->set_step(steps_.step(), motion);
    }
    if (steps_.step() == lock::Step::SignIn) {
      if (LockWindow* field = home()) {
        field->focus_field();
      }
    }
  }

  void LockScreen::schedule_idle() {
    idle_timer_.disconnect();
    const std::optional<std::int64_t> deadline = steps_.deadline();
    if (!deadline) {
      return;
    }
    const std::int64_t wait = std::max<std::int64_t>(0, *deadline - now_ms());
    idle_timer_ = Glib::signal_timeout().connect(
        [this] {
          if (steps_.tick(now_ms())) {
            apply_step(true);
          } else {
            schedule_idle();
          }
          return false;
        },
        static_cast<unsigned>(wait) + 1U
    );
  }

  // ---- What the windows show ---------------------------------------------------------------

  void LockScreen::refresh_status() {
    const lock::StatusLine line = lock::status_line(status_, status_error_, caps_lock_, authenticating_);
    for (LockWindow* window : windows_) {
      window->set_status(line);
    }
  }

  void LockScreen::refresh_clock() {
    if (windows_.empty()) {
      return;
    }
    const config::Snapshot& s = s_.config.snapshot();
    const time_format::Moment moment = time_format::now(s.get_string("widget.clock.timezone"));
    const std::string time = time_format::format(kTimeFormat, moment);
    const std::string date = time_format::format(kDateFormat, moment);
    if (clock_watch_) {
      clock_watch_->set_needs_seconds(time_format::shows_seconds(kTimeFormat));
    }
    for (LockWindow* window : windows_) {
      window->set_clock(time, date);
    }
  }

  void LockScreen::refresh_identity() {
    const std::string name = account_.display_name();
    for (LockWindow* window : windows_) {
      window->set_identity(name, photo_);
    }
    if (windows_.empty()) {
      return;
    }
    // LOCK-05: the photo at twice the avatar's size, sharp up to a scale of 2.
    account_.photo(tokens::lock_avatar * 2, [this](services::AccountService::Photo photo) {
      if (photo) {
        auto bytes = Glib::Bytes::create(photo->rgba.data(), photo->rgba.size());
        photo_ = Gdk::MemoryTexture::create(
            photo->width, photo->height, Gdk::MemoryTexture::Format::R8G8B8A8, bytes,
            static_cast<gsize>(photo->width) * 4U
        );
      } else {
        photo_.reset();
      }
      const std::string current = account_.display_name();
      for (LockWindow* window : windows_) {
        window->set_identity(current, photo_);
      }
    });
  }

  void LockScreen::refresh_actions() {
    const config::Snapshot& s = s_.config.snapshot();
    std::vector<Action> actions;
    for (const std::string& id :
         lock::session_buttons(s.get_list("widget.session.actions"), s.get_list("widget.session.hidden_actions"))) {
      const std::optional<services::SessionAction> action = services::session_action_from_id(id);
      if (!action) {
        continue;
      }
      actions.push_back(
          Action{
              .id = id,
              .label = std::string{services::session_action_label(*action)},
              .glyph = services::session_action_glyph(*action),
              .sensitive = !s_.session.unavailable_reason(*action).has_value(),
              .destructive = *action == services::SessionAction::Shutdown, // D153
          }
      );
    }
    for (LockWindow* window : windows_) {
      window->set_actions(actions);
    }
  }

  Look LockScreen::look() const {
    const config::Snapshot& s = s_.config.snapshot();
    Look look;
    look.fill_mode = wallpaper::fill_mode_from(s.get_string("wallpaper.fill_mode")).value_or(wallpaper::FillMode::Crop);
    // Each lock window covers one output: span is drawn as crop (point 15).
    if (look.fill_mode == wallpaper::FillMode::Span) {
      look.fill_mode = wallpaper::FillMode::Crop;
    }
    look.fill = color_of(s.get_string("wallpaper.fill_color"));
    look.blur = static_cast<float>(s.get_number("lockscreen.blur_intensity"));
    look.tint_intensity = static_cast<float>(s.get_number("lockscreen.tint_intensity"));
    look.tint = color_of(s.get_string("lockscreen.tint_color"));
    return look;
  }

  void LockScreen::refresh_look() {
    const Look current = look();
    for (LockWindow* window : windows_) {
      window->set_look(current);
    }
  }

  void LockScreen::request_background(LockWindow& window) {
    if (window.blackout()) {
      return;
    }
    const config::Snapshot& s = s_.config.snapshot();
    const std::string connector = window.connector();
    // blurred_desktop: the capture, when there is one (point 15).
    if (s.get_bool("lockscreen.blurred_desktop")) {
      if (const auto capture = captures_.find(connector); capture != captures_.end()) {
        window.set_capture_image(capture->second);
        return;
      }
    }
    std::string path = s.get_string("lockscreen.wallpaper");
    if (!path.empty()) {
      path = wallpaper::expand_home(path, Glib::get_home_dir()).string();
    } else if (s.get_bool("wallpaper.enabled")) {
      path = s_.wallpaper.path_for(connector);
    }
    if (path.empty()) {
      window.set_image(nullptr); // The fill colour alone.
      return;
    }
    Gdk::Rectangle area;
    window.monitor()->get_geometry(area);
    const double scale = window.monitor()->get_scale();
    const wallpaper::Coverage coverage{
        static_cast<int>(std::ceil(area.get_width() * scale)), static_cast<int>(std::ceil(area.get_height() * scale))
    };
    LockWindow* target = &window;
    s_.wallpaper.decode(
        path, coverage, 0,
        [this, target, alive = std::weak_ptr<int>(alive_)](services::WallpaperService::ImagePtr image) {
          if (alive.expired() || std::ranges::find(windows_, target) == windows_.end()) {
            return; // The window went meanwhile.
          }
          target->set_image(std::move(image));
        }
    );
  }

  void LockScreen::update_mirrors() {
    LockWindow* field = home();
    const int length = field != nullptr ? field->password_length() : 0;
    for (LockWindow* window : windows_) {
      if (window != field && !window->blackout()) {
        window->set_mirror_length(length);
      }
    }
  }

  // ---- Do Not Disturb, sleep -------------------------------------------------------------------

  // LOCK-07: Do Not Disturb while locked, and what it was before afterwards.
  void LockScreen::sync_dnd() {
    const bool want = s_.lock.active() && s_.config.snapshot().get_bool("lockscreen.dnd");
    if (want) {
      if (!s_.notifications.dnd()) {
        auto_dnd_ = true;
        s_.notifications.set_dnd(true);
      }
      return;
    }
    if (auto_dnd_) {
      auto_dnd_ = false;
      s_.notifications.set_dnd(false);
    }
  }

  void LockScreen::follow_sleep_delay() {
    if (s_.lock.lock_before_suspend() && supported_) {
      s_.login.take_sleep_delay();
    } else {
      s_.login.release_sleep_delay();
    }
  }

  // Lock before sleep (LOCK-07, PWR-12; docs/parity/lockscreen.md, "Sleep").
  void LockScreen::on_sleep(bool sleeping) {
    fingerprint_.set_sleeping(sleeping);
    grace_.revoke(); // A lock across sleep never opens without a password.
    if (!sleeping) {
      hold_sleep_ = false;
      follow_sleep_delay();
      for (LockWindow* window : windows_) {
        window->queue_draw();
      }
      return;
    }
    if (!s_.lock.lock_before_suspend() || !supported_) {
      s_.login.release_sleep_delay();
      return;
    }
    if (locked_state() && s_.lock.shown()) {
      s_.login.release_sleep_delay();
      return;
    }
    hold_sleep_ = true;
    if (!s_.lock.active()) {
      if (const std::optional<std::string> reason = s_.lock.lock()) {
        kLog.warning("cannot lock before sleep: {}", *reason);
        hold_sleep_ = false;
        s_.login.release_sleep_delay();
      }
      grace_.revoke(); // lock() opened the grace window; a lock for sleep never offers it.
    }
  }

} // namespace shelly::ui::lock_ui
