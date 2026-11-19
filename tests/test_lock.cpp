// LOCK-01 to LOCK-09, LOCK-21 to LOCK-23: the lock screen's pure logic and the PAM
// helper's protocol and lifecycle (docs/parity/lockscreen.md).
#include "core/lock.hpp"
#include "pam_helper/protocol.hpp"
#include "services/pam_authenticator.hpp"
#include "support.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

namespace lock = shelly::lock;
namespace wp = shelly::wallpaper;
using Catch::Approx;

namespace {

  float middle(float low, float high) { return (low + high) / 2.0F; }
  float lowest(float low, float /*high*/) { return low; }

  std::vector<std::uint8_t>
  reply_bytes(std::uint8_t version, std::uint8_t status, std::int32_t code, const std::string& text) {
    std::vector<std::uint8_t> out{version, status};
    out.resize(2 + sizeof(code));
    std::memcpy(out.data() + 2, &code, sizeof(code));
    const auto length = static_cast<std::uint16_t>(text.size());
    out.resize(out.size() + sizeof(length));
    std::memcpy(out.data() + 6, &length, sizeof(length));
    out.insert(out.end(), text.begin(), text.end());
    return out;
  }

  // Runs one attempt against the fake helper in `mode`; nothing when it never finished.
  std::optional<shelly::services::PamAuthenticator::Result>
  attempt(const char* mode, const std::string& password, std::chrono::milliseconds timeout = std::chrono::seconds(5)) {
    shelly::test::ScopedEnv env("SHELLY_FAKE_PAM_MODE", mode);
    shelly::services::PamAuthenticator authenticator(SHELLY_FAKE_PAM_HELPER, timeout);
    std::optional<shelly::services::PamAuthenticator::Result> result;
    REQUIRE(authenticator.start(password, [&](shelly::services::PamAuthenticator::Result r) {
      result = std::move(r);
    }));
    REQUIRE_FALSE(authenticator.start(password, [](shelly::services::PamAuthenticator::Result) {})); // One at a time.
    shelly::test::spin_until([&] { return result.has_value(); }, 10000);
    return result;
  }

} // namespace

TEST_CASE("Lock transitions pick one effect of the pool with the reference's parameters", "[lock]") {
  CHECK_FALSE(lock::choose_effect({}, 0.3F, middle).has_value());

  const std::vector<wp::Transition> all = {
      wp::Transition::Fade,
      wp::Transition::Wipe,
      wp::Transition::Disc,
      wp::Transition::Stripes,
  };
  // The middle of [0, 4) is 2: Disc, centred at the middle of [0.2, 0.8).
  const std::optional<lock::Effect> disc = lock::choose_effect(all, 0.25F, middle);
  REQUIRE(disc);
  CHECK(disc->transition == wp::Transition::Disc);
  CHECK(disc->params.center_x == Approx(0.5F));
  CHECK(disc->params.smoothness == Approx(0.25F));

  const std::optional<lock::Effect> stripes = lock::choose_effect({wp::Transition::Stripes}, 0.3F, lowest);
  REQUIRE(stripes);
  CHECK(stripes->params.stripe_count == Approx(4.0F));
  CHECK(stripes->params.angle == Approx(0.0F));

  const std::optional<lock::Effect> diamond = lock::choose_effect({wp::Transition::Diamond}, 0.3F, lowest);
  REQUIRE(diamond);
  CHECK(diamond->params.cell_size == Approx(0.0345F));

  // Unused parameters keep the reference's defaults.
  const std::optional<lock::Effect> fade = lock::choose_effect({wp::Transition::Fade}, 0.3F, lowest);
  REQUIRE(fade);
  CHECK(fade->params.stripe_count == Approx(12.0F));
  CHECK(fade->params.angle == Approx(30.0F));
  CHECK(fade->params.cell_size == Approx(0.04F));
}

TEST_CASE("The steps follow LOCK-03 and LOCK-04", "[lock]") {
  lock::Steps steps;
  CHECK(steps.step() == lock::Step::Cover);
  CHECK_FALSE(steps.deadline().has_value());

  SECTION("Escape on the cover does nothing") {
    CHECK(steps.escape(true, 0) == lock::Steps::Escape::Nothing);
    CHECK(steps.step() == lock::Step::Cover);
  }

  SECTION("Any input lifts the cover; 30 s without input lowers it") {
    CHECK(steps.activity(1000));
    CHECK(steps.step() == lock::Step::SignIn);
    CHECK_FALSE(steps.activity(2000)); // Already up.
    REQUIRE(steps.deadline());
    CHECK(*steps.deadline() == 2000 + lock::kSignInIdleMs);
    CHECK_FALSE(steps.tick(2000 + lock::kSignInIdleMs - 1));
    CHECK(steps.tick(2000 + lock::kSignInIdleMs));
    CHECK(steps.step() == lock::Step::Cover);
  }

  SECTION("Escape clears a typed password first, then returns to the cover") {
    steps.activity(0);
    CHECK(steps.escape(false, 10) == lock::Steps::Escape::ClearField);
    CHECK(steps.step() == lock::Step::SignIn);
    CHECK(steps.escape(true, 20) == lock::Steps::Escape::ToCover);
    CHECK(steps.step() == lock::Step::Cover);
  }

  SECTION("No idle return while a password is being checked") {
    steps.activity(0);
    steps.set_busy(true, 100);
    CHECK_FALSE(steps.deadline().has_value());
    CHECK_FALSE(steps.tick(100 + 10 * lock::kSignInIdleMs));
    CHECK(steps.escape(true, 200) == lock::Steps::Escape::Nothing);
    steps.set_busy(false, 5000);
    REQUIRE(steps.deadline());
    CHECK(*steps.deadline() == 5000 + lock::kSignInIdleMs);
  }

  SECTION("A new lock starts on the cover") {
    steps.activity(0);
    steps.reset();
    CHECK(steps.step() == lock::Step::Cover);
  }
}

TEST_CASE("The grace window counts on the boot clock and can be revoked", "[lock]") {
  lock::Grace grace;
  CHECK_FALSE(grace.active(0, 5));
  grace.start(1000);
  CHECK_FALSE(grace.active(1000, 0)); // 0 seconds: off.
  CHECK(grace.active(1000, 5));
  CHECK(grace.active(5999, 5));
  CHECK_FALSE(grace.active(6000, 5));
  CHECK_FALSE(grace.active(999, 5)); // Before the lock.
  grace.revoke();
  CHECK_FALSE(grace.active(2000, 5));
}

TEST_CASE("The status line puts errors, then Caps Lock, then the status, then the hint", "[lock]") {
  CHECK(lock::status_line("", false, false, false) == lock::StatusLine{std::string{lock::kReadyHint}, false});
  CHECK(lock::status_line("", false, true, false) == lock::StatusLine{std::string{lock::kCapsLockOn}, true});
  CHECK(
      lock::status_line("Authentication failure", true, true, false) == lock::StatusLine{"Authentication failure", true}
  );
  CHECK(lock::status_line("", false, false, true) == lock::StatusLine{std::string{lock::kAuthenticating}, false});
  CHECK(
      lock::status_line("Place your finger on the reader", false, false, false)
      == lock::StatusLine{"Place your finger on the reader", false}
  );
  CHECK(lock::status_line("Place your finger on the reader", false, true, false).text == lock::kCapsLockOn);
}

TEST_CASE("The Sign-in step offers the session panel's actions without Lock", "[lock]") {
  const std::vector<std::string> order = {"lock", "logout", "suspend", "reboot", "shutdown"};
  CHECK(lock::session_buttons(order, {}) == std::vector<std::string>{"logout", "suspend", "reboot", "shutdown"});
  CHECK(lock::session_buttons(order, {"reboot"}) == std::vector<std::string>{"logout", "suspend", "shutdown"});
  CHECK(lock::session_buttons({"shutdown", "lock", "suspend"}, {}) == std::vector<std::string>{"shutdown", "suspend"});
  // Everything hidden means none, not the defaults (docs/parity/lockscreen.md, point 8).
  CHECK(lock::session_buttons(order, {"logout", "suspend", "reboot", "shutdown"}).empty());
}

TEST_CASE("Only chosen monitors show the lock screen, unless none of them is there", "[lock]") {
  const lock::Output dp1{"DP-1", "Dell U2720Q DELL"};
  const lock::Output edp{"eDP-1", "Built-in display BOE"};
  const std::vector<lock::Output> both = {dp1, edp};
  CHECK(lock::shows_lock_screen({}, both, dp1));
  CHECK(lock::shows_lock_screen({"DP-1"}, both, dp1));
  CHECK_FALSE(lock::shows_lock_screen({"DP-1"}, both, edp));
  CHECK(lock::shows_lock_screen({"Dell"}, both, dp1));     // A word of the description.
  CHECK(lock::shows_lock_screen({"HDMI-A-1"}, both, edp)); // Not connected: every output.
}

TEST_CASE("Captures become upright RGBA", "[lock]") {
  SECTION("ARGB8888 and XRGB8888 are BGRA in memory") {
    const std::uint8_t pixels[] = {10, 20, 30, 40, 1, 2, 3, 4};
    const std::optional<lock::Image> argb = lock::convert_capture(pixels, 2, 1, 8, lock::shm::kArgb8888, false);
    REQUIRE(argb);
    CHECK(argb->rgba == std::vector<std::uint8_t>{30, 20, 10, 40, 3, 2, 1, 4});
    const std::optional<lock::Image> xrgb = lock::convert_capture(pixels, 2, 1, 8, lock::shm::kXrgb8888, false);
    REQUIRE(xrgb);
    CHECK(xrgb->rgba == std::vector<std::uint8_t>{30, 20, 10, 255, 3, 2, 1, 255});
  }

  SECTION("ABGR8888 is RGBA in memory; padding at the end of a row is skipped") {
    const std::uint8_t pixels[] = {1, 2, 3, 4, 9, 9, 9, 9, 5, 6, 7, 8, 9, 9, 9, 9};
    const std::optional<lock::Image> image = lock::convert_capture(pixels, 1, 2, 8, lock::shm::kAbgr8888, false);
    REQUIRE(image);
    CHECK(image->rgba == std::vector<std::uint8_t>{1, 2, 3, 4, 5, 6, 7, 8});
  }

  SECTION("Ten-bit channels are narrowed") {
    // XRGB2101010: red 0x3FF, green 0, blue 0x200.
    const std::uint32_t value = (0x3FFU << 20U) | 0x200U;
    std::uint8_t pixel[4];
    std::memcpy(pixel, &value, 4);
    const std::optional<lock::Image> image = lock::convert_capture(pixel, 1, 1, 4, lock::shm::kXrgb2101010, false);
    REQUIRE(image);
    CHECK(image->rgba == std::vector<std::uint8_t>{255, 0, 128, 255});
  }

  SECTION("An upside-down buffer is flipped") {
    const std::uint8_t pixels[] = {1, 1, 1, 1, 2, 2, 2, 2};
    const std::optional<lock::Image> image = lock::convert_capture(pixels, 1, 2, 4, lock::shm::kAbgr8888, true);
    REQUIRE(image);
    CHECK(image->rgba == std::vector<std::uint8_t>{2, 2, 2, 2, 1, 1, 1, 1});
  }

  SECTION("A stride too short for the width is refused") {
    const std::uint8_t pixels[8] = {};
    CHECK_FALSE(lock::convert_capture(pixels, 4, 1, 8, lock::shm::kXrgb8888, false).has_value());
  }

  SECTION("A rotated output's capture is turned the way it is seen") {
    // 2 × 1 pixels A B, from an output turned 90 degrees: a portrait 1 × 2.
    lock::Image image{{'A', 0, 0, 0, 'B', 0, 0, 0}, 2, 1};
    lock::orient_capture(image, 1, 1080, 1920);
    CHECK(image.width == 1);
    CHECK(image.height == 2);
    CHECK(image.rgba[0] == 'A');
    CHECK(image.rgba[4] == 'B');

    lock::Image again{{'A', 0, 0, 0, 'B', 0, 0, 0}, 2, 1};
    lock::orient_capture(again, 3, 1080, 1920);
    CHECK(again.rgba[0] == 'B');

    // Already upright: left alone.
    lock::Image upright{{'A', 0, 0, 0, 'B', 0, 0, 0}, 1, 2};
    lock::orient_capture(upright, 1, 1080, 1920);
    CHECK(upright.width == 1);
    CHECK(upright.rgba[0] == 'A');

    lock::Image turned{{'A', 0, 0, 0, 'B', 0, 0, 0}, 2, 1};
    lock::orient_capture(turned, 2, 1920, 1080);
    CHECK(turned.rgba[0] == 'B');
  }
}

TEST_CASE("fprintd's results are read as the reference reads them", "[lock]") {
  CHECK(lock::parse_verify("verify-match") == lock::Verify::Match);
  CHECK(lock::parse_verify("verify-no-match") == lock::Verify::NoMatch);
  CHECK(lock::parse_verify("verify-retry-scan") == lock::Verify::Retry);
  CHECK(lock::parse_verify("verify-disconnected") == lock::Verify::Disconnected);
  CHECK(lock::parse_verify("verify-unknown-error") == lock::Verify::Error);
  CHECK(lock::parse_verify("something else") == lock::Verify::Invalid);
}

TEST_CASE("The lock marker lives in the runtime directory", "[lock]") {
  CHECK(lock::marker_path("/run/user/1000") == std::filesystem::path{"/run/user/1000/shelly-locked"});
  CHECK(lock::marker_path({}).empty());
}

TEST_CASE("The helper's reply is read only when whole and well formed", "[lock][pam]") {
  namespace ph = shelly::pam_helper;
  bool complete = false;

  const std::vector<std::uint8_t> ok = reply_bytes(ph::kProtocolVersion, 0, 0, "");
  const std::optional<ph::Reply> success = ph::parse_reply(ok.data(), ok.size(), complete);
  CHECK(complete);
  REQUIRE(success);
  CHECK(success->status == ph::Status::Success);

  const std::vector<std::uint8_t> failed = reply_bytes(ph::kProtocolVersion, 1, 7, "Authentication failure");
  CHECK_FALSE(ph::parse_reply(failed.data(), 5, complete).has_value());
  CHECK_FALSE(complete); // Not yet whole.
  const std::optional<ph::Reply> refused = ph::parse_reply(failed.data(), failed.size(), complete);
  REQUIRE(refused);
  CHECK(refused->pam_code == 7);
  CHECK(refused->message == "Authentication failure");

  const std::vector<std::uint8_t> other_version = reply_bytes(9, 0, 0, "");
  CHECK_FALSE(ph::parse_reply(other_version.data(), 1, complete).has_value());
  CHECK(complete); // Can never become a reply.

  const std::vector<std::uint8_t> unknown_status = reply_bytes(ph::kProtocolVersion, 42, 0, "");
  CHECK_FALSE(ph::parse_reply(unknown_status.data(), unknown_status.size(), complete).has_value());
  CHECK(complete);
}

TEST_CASE("Only a helper that says yes and exits 0 unlocks (LOCK-21)", "[lock][pam]") {
  SECTION("The right password") {
    const auto result = attempt("check", "right");
    REQUIRE(result);
    CHECK(result->success);
  }
  SECTION("A wrong password brings PAM's message") {
    const auto result = attempt("check", "wrong");
    REQUIRE(result);
    CHECK_FALSE(result->success);
    CHECK(result->message == "Authentication failure");
  }
  SECTION("An empty password is passed on like any other") {
    const auto result = attempt("check", "");
    REQUIRE(result);
    CHECK_FALSE(result->success);
  }
  SECTION("A helper that crashes") {
    const auto result = attempt("crash", "right");
    REQUIRE(result);
    CHECK_FALSE(result->success);
  }
  SECTION("A helper that answers in another protocol") {
    const auto result = attempt("garbage", "right");
    REQUIRE(result);
    CHECK_FALSE(result->success);
  }
  SECTION("A helper whose word and exit status disagree") {
    const auto result = attempt("liar", "right");
    REQUIRE(result);
    CHECK_FALSE(result->success);
  }
  SECTION("A helper that says nothing") {
    const auto result = attempt("silent", "right");
    REQUIRE(result);
    CHECK_FALSE(result->success);
  }
  SECTION("A helper that does not answer is stopped after the time limit") {
    const auto started = std::chrono::steady_clock::now();
    const auto result = attempt("hang", "right", std::chrono::milliseconds(300));
    REQUIRE(result);
    CHECK_FALSE(result->success);
    CHECK(result->message == "Authentication timed out");
    CHECK(std::chrono::steady_clock::now() - started < std::chrono::seconds(5));
  }
}

TEST_CASE("A missing helper never unlocks", "[lock][pam]") {
  shelly::services::PamAuthenticator authenticator("/nonexistent/shelly-pam-helper");
  std::optional<shelly::services::PamAuthenticator::Result> result;
  REQUIRE(authenticator.start("right", [&](shelly::services::PamAuthenticator::Result r) { result = std::move(r); }));
  CHECK_FALSE(result.has_value()); // Reported from the main loop, not from start().
  shelly::test::spin_until([&] { return result.has_value(); });
  REQUIRE(result);
  CHECK_FALSE(result->success);
}

TEST_CASE("A cancelled attempt never reports", "[lock][pam]") {
  shelly::test::ScopedEnv env("SHELLY_FAKE_PAM_MODE", "hang");
  shelly::services::PamAuthenticator authenticator(SHELLY_FAKE_PAM_HELPER);
  bool reported = false;
  REQUIRE(authenticator.start("right", [&](shelly::services::PamAuthenticator::Result) { reported = true; }));
  authenticator.cancel();
  CHECK_FALSE(authenticator.busy());
  shelly::test::spin_for(200);
  CHECK_FALSE(reported);
}
