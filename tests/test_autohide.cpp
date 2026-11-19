// BAR-07, BAR-13 to BAR-15, DS-42: the bar's auto-hide with a fake clock
// (docs/parity/bar.md, "Auto-hide and smart auto-hide").
#include "core/autohide.hpp"

#include <catch2/catch_test_macros.hpp>

namespace autohide = shelly::autohide;
using autohide::Mode;

TEST_CASE("Auto-hide modes come from the config's words", "[autohide]") {
  CHECK(autohide::mode_from_config("off") == Mode::Off);
  CHECK(autohide::mode_from_config("on") == Mode::On);
  CHECK(autohide::mode_from_config("smart") == Mode::Smart);
  CHECK(autohide::mode_from_config("") == Mode::Off);
  CHECK(autohide::mode_from_config("sometimes") == Mode::Off);
}

TEST_CASE("Off: always shown and reserving its space", "[autohide]") {
  // BAR-13.
  autohide::Machine machine;
  CHECK(machine.mode() == Mode::Off);
  CHECK(machine.shown());
  CHECK(machine.reserves());
  machine.set_pointer_inside(false);
  CHECK(machine.shown());
  // No workspace-switch reveal to schedule: the bar is there anyway.
  machine.set_active_workspace("1", 0);
  machine.set_active_workspace("2", 10);
  CHECK_FALSE(machine.deadline().has_value());
}

TEST_CASE("On: hidden until the pointer reaches the edge, hidden again when it leaves", "[autohide]") {
  // BAR-14.
  autohide::Machine machine;
  machine.set_mode(Mode::On);
  CHECK_FALSE(machine.shown()); // The reference starts an On bar hidden.
  CHECK_FALSE(machine.reserves());

  machine.set_pointer_inside(true);
  CHECK(machine.shown());
  machine.set_pointer_inside(false);
  CHECK_FALSE(machine.shown());
  // Hidden or shown, an auto-hide bar reserves nothing (D234).
  machine.set_pointer_inside(true);
  CHECK_FALSE(machine.reserves());
}

TEST_CASE("A panel opened from the bar keeps it revealed", "[autohide]") {
  // DS-42.
  autohide::Machine machine;
  machine.set_mode(Mode::On);
  machine.set_pointer_inside(true);
  machine.set_panel_open(true);
  machine.set_pointer_inside(false); // Moving into the panel.
  CHECK(machine.shown());
  machine.set_panel_open(false);
  CHECK_FALSE(machine.shown());

  // Closed with the pointer resting on the bar: it stays.
  machine.set_panel_open(true);
  machine.set_pointer_inside(true);
  machine.set_panel_open(false);
  CHECK(machine.shown());
}

TEST_CASE("A workspace switch reveals a hidden bar briefly", "[autohide]") {
  // The reference's show_on_workspace_switch, fixed on (BAR-14): 80 ms, then 450 ms.
  autohide::Machine machine;
  machine.set_mode(Mode::On);

  // The first workspace seen is no switch.
  machine.set_active_workspace("1", 1000);
  CHECK_FALSE(machine.deadline().has_value());
  // The same one reported again is none either.
  machine.set_active_workspace("1", 1100);
  CHECK_FALSE(machine.deadline().has_value());
  // An output without an active workspace for a moment remembers the last one.
  machine.set_active_workspace("", 1150);
  CHECK_FALSE(machine.deadline().has_value());

  machine.set_active_workspace("2", 2000);
  CHECK_FALSE(machine.shown());
  REQUIRE(machine.deadline() == 2000 + autohide::kRevealDebounceMs);
  machine.tick(2079);
  CHECK_FALSE(machine.shown());
  machine.tick(2080);
  CHECK(machine.shown());
  REQUIRE(machine.deadline() == 2080 + autohide::kPeekHoldMs);
  machine.tick(2529);
  CHECK(machine.shown());
  machine.tick(2530);
  CHECK_FALSE(machine.shown());
  CHECK_FALSE(machine.deadline().has_value());
}

TEST_CASE("Quick switches restart the debounce; the pointer outlasts the reveal", "[autohide]") {
  autohide::Machine machine;
  machine.set_mode(Mode::On);
  machine.set_active_workspace("1", 0);

  machine.set_active_workspace("2", 1000);
  machine.set_active_workspace("3", 1050); // Within the debounce: it starts again.
  REQUIRE(machine.deadline() == 1130);
  machine.tick(1130);
  CHECK(machine.shown());

  // A switch during the reveal: the bar stays up until the later reveal ends.
  machine.set_active_workspace("4", 1300);
  REQUIRE(machine.deadline() == 1380);
  machine.tick(1380);
  REQUIRE(machine.deadline() == 1830);
  machine.tick(1829);
  CHECK(machine.shown());

  // The pointer came onto the bar meanwhile: the end of the reveal does not hide it.
  machine.set_pointer_inside(true);
  machine.tick(1830);
  CHECK(machine.shown());
  machine.set_pointer_inside(false);
  CHECK_FALSE(machine.shown());
}

TEST_CASE("Smart: shown while pinned, hidden otherwise, revealed from the edge", "[autohide]") {
  // BAR-15.
  autohide::Machine machine;
  machine.set_mode(Mode::Smart);
  machine.set_pinned(true); // An empty workspace, or the overview.
  CHECK(machine.shown());
  CHECK_FALSE(machine.reserves());

  // A window opens: hidden, unless the pointer is on the bar.
  machine.set_pinned(false);
  CHECK_FALSE(machine.shown());
  machine.set_pointer_inside(true);
  CHECK(machine.shown());
  machine.set_pinned(true);
  machine.set_pointer_inside(false);
  CHECK(machine.shown()); // Pinned: leaving does not hide it.

  // Pinned only counts in Smart.
  machine.set_mode(Mode::On);
  CHECK_FALSE(machine.shown());
}

TEST_CASE("Smart: leaving an empty workspace keeps the bar up for the reveal", "[autohide]") {
  // The reference does not hide while its workspace-switch debounce runs: a bar pinned on
  // an empty workspace stays through the switch to a busy one, then hides 530 ms later.
  autohide::Machine machine;
  machine.set_mode(Mode::Smart);
  machine.set_active_workspace("1", 0);
  machine.set_pinned(true);
  CHECK(machine.shown());

  // The bar window reports the workspace first, then what is on it.
  machine.set_active_workspace("2", 1000);
  machine.set_pinned(false);
  CHECK(machine.shown());
  machine.tick(1080);
  CHECK(machine.shown());
  machine.tick(1530);
  CHECK_FALSE(machine.shown());

  // A hidden bar does not show during the debounce, only after it.
  machine.set_active_workspace("3", 2000);
  CHECK_FALSE(machine.shown());
  machine.tick(2080);
  CHECK(machine.shown());
}

TEST_CASE("Changing the mode drops a reveal in progress", "[autohide]") {
  autohide::Machine machine;
  machine.set_mode(Mode::On);
  machine.set_active_workspace("1", 0);
  machine.set_active_workspace("2", 100);
  machine.tick(180);
  CHECK(machine.shown());

  machine.set_mode(Mode::Smart);
  CHECK_FALSE(machine.deadline().has_value());
  CHECK_FALSE(machine.shown());

  machine.set_mode(Mode::Off);
  CHECK(machine.shown());
  CHECK(machine.reserves());
}

TEST_CASE("A hidden bar keeps a 3 px strip along its edge for the pointer", "[autohide]") {
  using autohide::Rect;
  using autohide::Side;
  CHECK(autohide::trigger_strip(Side::Top, 1920, 34) == Rect{0, 0, 1920, 3});
  CHECK(autohide::trigger_strip(Side::Bottom, 1920, 34) == Rect{0, 31, 1920, 3});
  CHECK(autohide::trigger_strip(Side::Left, 34, 1080) == Rect{0, 0, 3, 1080});
  CHECK(autohide::trigger_strip(Side::Right, 34, 1080) == Rect{31, 0, 3, 1080});
  // Never deeper than the surface, nothing for a surface without size.
  CHECK(autohide::trigger_strip(Side::Top, 100, 2) == Rect{0, 0, 100, 2});
  CHECK(autohide::trigger_strip(Side::Bottom, 0, 0) == Rect{0, 0, 0, 0});

  // It slides its thickness and 4 px more.
  CHECK(autohide::slide_distance(34) == 38);
}
