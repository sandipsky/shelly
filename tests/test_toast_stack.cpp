// NOT-02, TEST-01: where toasts sit (docs/parity/notifications.md, "Stacking").
#include "core/toast_stack.hpp"

#include <catch2/catch_test_macros.hpp>
#include <vector>

using shelly::notifications::ToastStack;

namespace {

  ToastStack make(int available, bool newest_on_edge = false, bool collapse = true, int max_visible = 0) {
    ToastStack stack;
    stack.set_options(ToastStack::Options{10, available, newest_on_edge, collapse, max_visible});
    return stack;
  }

  int position(const ToastStack& stack, std::uint32_t id) {
    const ToastStack::Entry* entry = stack.find(id);
    REQUIRE(entry != nullptr);
    return entry->position;
  }

} // namespace

TEST_CASE("toasts stack from the edge with a gap", "[toasts]") {
  ToastStack stack = make(1000);
  CHECK(stack.add(1, 100).shown == std::vector<std::uint32_t>{1});
  stack.add(2, 50);
  stack.add(3, 80);
  CHECK(position(stack, 1) == 0);
  CHECK(position(stack, 2) == 110);
  CHECK(position(stack, 3) == 170);
}

TEST_CASE("a toast that does not fit waits and comes back oldest first", "[toasts]") {
  ToastStack stack = make(300);
  stack.add(1, 100);
  stack.add(2, 100);
  const ToastStack::Changes third = stack.add(3, 100); // 220 + 100 > 300
  CHECK(third.queued == std::vector<std::uint32_t>{3});
  stack.add(4, 50);
  CHECK(position(stack, 4) == 220); // Smaller, fits after the second.

  const ToastStack::Changes freed = stack.remove(1);
  // Collapse moves 2 and 4 to the edge; 3 then fits.
  CHECK(position(stack, 2) == 0);
  CHECK(position(stack, 4) == 110);
  CHECK(freed.shown == std::vector<std::uint32_t>{3});
  CHECK(position(stack, 3) == 170);
}

TEST_CASE("without collapse a gap stays and a new toast fills it", "[toasts]") {
  ToastStack stack = make(1000, false, false);
  stack.add(1, 100);
  stack.add(2, 100);
  stack.add(3, 100);
  stack.remove(2);
  CHECK(position(stack, 3) == 220);
  stack.add(4, 80);
  CHECK(position(stack, 4) == 110);
}

TEST_CASE("newest on edge pushes older toasts away", "[toasts]") {
  ToastStack stack = make(1000, true);
  stack.add(1, 100);
  stack.add(2, 50);
  CHECK(position(stack, 2) == 0);
  CHECK(position(stack, 1) == 60);
  stack.add(3, 30);
  CHECK(position(stack, 3) == 0);
  CHECK(position(stack, 2) == 40);
  CHECK(position(stack, 1) == 100);

  SECTION("the oldest falls off the far end into the queue") {
    ToastStack small = make(220, true);
    small.add(1, 100);
    small.add(2, 100);
    const ToastStack::Changes changes = small.add(3, 50);
    CHECK(changes.queued == std::vector<std::uint32_t>{1});
    CHECK(position(small, 3) == 0);
    CHECK(position(small, 2) == 60);
  }
}

TEST_CASE("max_visible queues the oldest", "[toasts]") {
  ToastStack stack = make(1000, false, true, 2);
  stack.add(1, 50);
  stack.add(2, 50);
  const ToastStack::Changes changes = stack.add(3, 50);
  CHECK(changes.queued == std::vector<std::uint32_t>{1});
  CHECK(position(stack, 2) == 0);
  CHECK(position(stack, 3) == 60);
  const ToastStack::Changes back = stack.remove(3);
  CHECK(back.shown == std::vector<std::uint32_t>{1});
}

TEST_CASE("nothing moves while the pointer holds the stack", "[toasts]") {
  ToastStack stack = make(1000);
  stack.add(1, 100);
  stack.add(2, 100);
  stack.hold(true);
  stack.remove(1);
  CHECK(position(stack, 2) == 110);
  stack.hold(false);
  CHECK(position(stack, 2) == 0);
}

TEST_CASE("a taller toast moves the one it runs into", "[toasts]") {
  ToastStack stack = make(1000, false, false);
  stack.add(1, 100);
  stack.add(2, 100);
  stack.resize(1, 150);
  CHECK(position(stack, 2) == 160); // Queued, and back at once after the taller one.

  SECTION("without room it waits") {
    ToastStack tight = make(250, false, false);
    tight.add(1, 100);
    tight.add(2, 100);
    const ToastStack::Changes changes = tight.resize(1, 150);
    CHECK(changes.queued == std::vector<std::uint32_t>{2});
  }
}

TEST_CASE("new options re-place everything in order", "[toasts]") {
  ToastStack stack = make(1000);
  stack.add(1, 100);
  stack.add(2, 100);
  stack.add(3, 100);
  const ToastStack::Changes changes = stack.set_options(ToastStack::Options{10, 1000, false, true, 1});
  CHECK(changes.queued == std::vector<std::uint32_t>{2, 3});
  CHECK(position(stack, 1) == 0);
}
