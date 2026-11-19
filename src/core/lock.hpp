#pragma once

#include "core/wallpaper.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The lock screen's logic that needs no display (LOCK-01 to LOCK-09, LOCK-20 to LOCK-25;
// docs/parity/lockscreen.md): which transition runs, the two steps, the grace period, the
// status line, the session buttons, which outputs show the lock screen, and turning a
// screen capture into an image. Pure, with injected clocks and randomness, so it is
// unit-tested.
//
// The transition choice, the grace period, the status rules, the capture conversion and
// the fingerprint results follow Noctalia v5.5.0 (src/shell/lockscreen/lock_screen.cpp,
// lock_surface.cpp; src/capture/screencopy_capture.cpp, screencopy_util.cpp;
// src/auth/fingerprint_authenticator.cpp). Copyright (c) 2026 noctalia-dev. MIT licence;
// see THIRD_PARTY_NOTICES.md.
namespace shelly::lock {

  // ---- Transitions (LOCK-07) ------------------------------------------------------------

  // The effect a lock or unlock animation uses. The twelve effects are the wallpaper's,
  // drawn by the lock's own shader (a mask over the desktop capture).
  struct Effect {
    wallpaper::Transition transition = wallpaper::Transition::Fade;
    wallpaper::TransitionParams params;

    bool operator==(const Effect&) const = default;
  };

  // The reference's defaults for parameters an effect does not choose.
  [[nodiscard]] wallpaper::TransitionParams default_params();

  // One effect from `pool` at random, with its random parameters (the reference's
  // chooseTransition()); nothing when the pool is empty. `aspect_ratio` is set per surface
  // later.
  [[nodiscard]] std::optional<Effect>
  choose_effect(const std::vector<wallpaper::Transition>& pool, float smoothness, const wallpaper::Uniform& uniform);

  // ---- The two steps (LOCK-03, LOCK-04) ------------------------------------------------

  enum class Step { Cover, SignIn };

  // LOCK-04: Sign-in returns to Cover after this long without input [ASSUMED].
  inline constexpr std::int64_t kSignInIdleMs = 30000;

  // Which step shows, and when Sign-in gives way to Cover. Times are milliseconds on a
  // monotonic clock, passed in.
  class Steps {
  public:
    enum class Escape { ClearField, ToCover, Nothing };

    [[nodiscard]] Step step() const { return step_; }

    // A new lock starts on Cover.
    void reset();

    // Any input (a key, a click, a scroll, a touch) at `now`: Cover moves to Sign-in, and
    // Sign-in's idle time starts again. True when the step changed.
    bool activity(std::int64_t now);

    // Escape at `now`: clears a non-empty field first, then returns to Cover (LOCK-04).
    // On Cover it does nothing.
    Escape escape(bool field_empty, std::int64_t now);

    // While a password is being checked the idle time does not run; it starts again
    // when the answer arrives.
    void set_busy(bool busy, std::int64_t now);

    // When Sign-in returns to Cover, if nothing happens before; nothing on Cover or while
    // busy.
    [[nodiscard]] std::optional<std::int64_t> deadline() const;

    // Returns to Cover when the deadline has passed. True when the step changed.
    bool tick(std::int64_t now);

  private:
    Step step_ = Step::Cover;
    std::int64_t last_input_ = 0;
    bool busy_ = false;
  };

  // ---- Grace period (LOCK-21) -------------------------------------------------------------

  // A pointer counts as moved once it is this far from where it entered.
  inline constexpr double kGraceMoveDistance = 5.0;

  // The reference's opt-in window after locking in which any key or a pointer move
  // unlocks without a password. Times are milliseconds on CLOCK_BOOTTIME, so a suspend
  // counts and a clock change cannot reopen it.
  class Grace {
  public:
    void start(std::int64_t now) {
      started_ = now;
      armed_ = true;
    }
    // Sleep and resume take it away for the rest of this lock.
    void revoke() { armed_ = false; }
    [[nodiscard]] bool active(std::int64_t now, std::int64_t seconds) const {
      return armed_ && seconds > 0 && now >= started_ && now < started_ + seconds * 1000;
    }

  private:
    std::int64_t started_ = 0;
    bool armed_ = false;
  };

  // ---- Status line (LOCK-02) ------------------------------------------------------------

  inline constexpr std::string_view kReadyHint = "Type your password and press Enter.";
  inline constexpr std::string_view kCapsLockOn = "Caps Lock is on";
  inline constexpr std::string_view kAuthenticating = "Authenticating…";
  inline constexpr std::string_view kPasswordCleared = "Password cleared";
  inline constexpr std::string_view kUnlocked = "Unlocked";

  struct StatusLine {
    std::string text;
    bool error = false;

    bool operator==(const StatusLine&) const = default;
  };

  // The reference's order: an error, then Caps Lock, then the current status
  // (authenticating, the fingerprint's prompts), then the hint.
  [[nodiscard]] StatusLine
  status_line(const std::string& status, bool status_is_error, bool caps_lock, bool authenticating);

  // ---- Session buttons (LOCK-02) ---------------------------------------------------------

  // The session actions the Sign-in step offers: the panel's order, without the hidden
  // ones and without Lock (docs/parity/lockscreen.md, point 8).
  [[nodiscard]] std::vector<std::string>
  session_buttons(const std::vector<std::string>& order, const std::vector<std::string>& hidden);

  // ---- Monitors (LOCK-07) -------------------------------------------------------------------

  struct Output {
    std::string connector;
    std::string description; // Description, manufacturer and model, for selectors.
  };

  // Whether `output` shows the lock screen; the others stay black. Every output does when
  // no selector is given or none matches an output that is present (the reference).
  [[nodiscard]] bool shows_lock_screen(
      const std::vector<std::string>& selectors, const std::vector<Output>& present, const Output& output
  );

  // ---- Desktop captures --------------------------------------------------------------------

  // An image, top row first, RGBA with straight alpha.
  struct Image {
    std::vector<std::uint8_t> rgba;
    int width = 0;
    int height = 0;
  };

  // wl_shm formats a capture can arrive in (values from wayland.xml and drm_fourcc.h).
  namespace shm {
    inline constexpr std::uint32_t kArgb8888 = 0;
    inline constexpr std::uint32_t kXrgb8888 = 1;
    inline constexpr std::uint32_t kAbgr8888 = 0x34324241;
    inline constexpr std::uint32_t kXbgr8888 = 0x34324258;
    inline constexpr std::uint32_t kXrgb2101010 = 0x30335258;
    inline constexpr std::uint32_t kArgb2101010 = 0x30335241;
    inline constexpr std::uint32_t kXbgr2101010 = 0x30334258;
    inline constexpr std::uint32_t kAbgr2101010 = 0x30334241;
    inline constexpr std::uint32_t kRgbx1010102 = 0x30335852;
    inline constexpr std::uint32_t kRgba1010102 = 0x30334152;
    inline constexpr std::uint32_t kBgrx1010102 = 0x30335842;
    inline constexpr std::uint32_t kBgra1010102 = 0x30334142;
  } // namespace shm

  // A captured buffer turned into an Image: 8-bit channels, 10-bit ones narrowed, rows
  // flipped when the compositor says the buffer is upside down. Nothing for a layout the
  // reference does not read either.
  [[nodiscard]] std::optional<Image>
  convert_capture(const std::uint8_t* data, int width, int height, int stride, std::uint32_t format, bool y_inverted);

  // Turns a capture taken in the output's buffer space to the way the output is seen,
  // given its wl_output transform (0 to 7). A capture that already has the output's
  // logical orientation is left alone (a compositor may send it transformed).
  void orient_capture(Image& image, int transform, int logical_width, int logical_height);

  // ---- Fingerprint (LOCK-07) -------------------------------------------------------------

  enum class Verify { Invalid, NoMatch, Match, Retry, SwipeTooShort, NotCentered, RemoveAndRetry, Disconnected, Error };

  // fprintd's VerifyStatus result.
  [[nodiscard]] Verify parse_verify(std::string_view result);

  // fprintd's messages, as the reference words them.
  inline constexpr std::string_view kFingerReady = "Place your finger on the reader";
  inline constexpr std::string_view kFingerPresent = "Reading fingerprint…";
  inline constexpr std::string_view kFingerNoMatch = "Fingerprint did not match";
  inline constexpr std::string_view kFingerRetry = "Please scan your fingerprint again";
  inline constexpr std::string_view kFingerSwipeTooShort = "Swipe was too short, try again";
  inline constexpr std::string_view kFingerNotCentered = "Center your finger and try again";
  inline constexpr std::string_view kFingerRemoveAndRetry = "Remove your finger and try again";
  inline constexpr std::string_view kFingerDisconnected = "Fingerprint reader disconnected";
  inline constexpr std::string_view kFingerError = "Fingerprint authentication error";
  inline constexpr std::string_view kFingerTooMany = "Fingerprint disabled (too many attempts)";

  // ---- The marker (LOCK-22) ---------------------------------------------------------------

  // $XDG_RUNTIME_DIR/shelly-locked: there while Shelly holds or asked for a lock. Empty
  // when `runtime_dir` is.
  [[nodiscard]] std::filesystem::path marker_path(const std::filesystem::path& runtime_dir);

} // namespace shelly::lock
