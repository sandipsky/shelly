#include "core/scroll.hpp"
#include "core/time_format.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>

using shelly::ScrollStepper;
namespace time_format = shelly::time_format;

// ---- DS-43 ---------------------------------------------------------------------------------

TEST_CASE("A wheel notch is one step", "[scroll]") {
  ScrollStepper stepper;
  CHECK(stepper.wheel(1.0, 0) == 1);
  CHECK(stepper.wheel(1.0, 10) == 1); // Fast notches still count one each.
  CHECK(stepper.wheel(-1.0, 20) == -1);
  CHECK(stepper.wheel(1.0, 500) == 1);
}

TEST_CASE("A smooth wheel adds up to a whole notch", "[scroll]") {
  ScrollStepper stepper;
  CHECK(stepper.wheel(0.5, 0) == 0);
  CHECK(stepper.wheel(0.5, 10) == 1);
  CHECK(stepper.wheel(0.25, 20) == 0);
  // A pause ends the gesture: the quarter is forgotten.
  CHECK(stepper.wheel(0.75, 200) == 0);
}

TEST_CASE("A touchpad swipe steps deliberately", "[scroll]") {
  ScrollStepper stepper;
  // 20 units make a step.
  CHECK(stepper.touchpad(10.0, 0) == 0);
  CHECK(stepper.touchpad(12.0, 10) == 1);
  // Then no faster than one step per 80 ms; distance in between is dropped.
  CHECK(stepper.touchpad(25.0, 30) == 0);
  CHECK(stepper.touchpad(25.0, 60) == 0);
  CHECK(stepper.touchpad(25.0, 95) == 1);
  // One event never gives more than one step.
  CHECK(stepper.touchpad(200.0, 200) == 1);
}

TEST_CASE("Reversing direction responds at once", "[scroll]") {
  ScrollStepper stepper;
  CHECK(stepper.touchpad(15.0, 0) == 0);
  CHECK(stepper.touchpad(-25.0, 10) == -1); // What was collected the other way is dropped.
  CHECK(stepper.touchpad(30.0, 20) == 1);   // A new direction is a first step: no 80 ms wait.
}

TEST_CASE("Leaving the widget forgets a half step", "[scroll]") {
  ScrollStepper stepper;
  CHECK(stepper.touchpad(15.0, 0) == 0);
  stepper.reset();
  CHECK(stepper.touchpad(10.0, 10) == 0);
}

// ---- CLK-01 --------------------------------------------------------------------------------

namespace {

  // 2026-11-17 14:05:09 UTC, a Tuesday.
  constexpr std::int64_t kMoment = 1794924309;

  std::string fmt(const char* format, const char* zone = "UTC") {
    return time_format::format(format, time_format::moment_at(kMoment, zone));
  }

} // namespace

TEST_CASE("Chrono-style fields go to strftime", "[clock]") {
  CHECK(fmt("{:%H:%M}") == "14:05");
  CHECK(fmt("%H:%M:%S") == "14:05:09");
  CHECK(fmt("{:%H:%M} on {:%Y-%m-%d}") == "14:05 on 2026-11-17");
  // Fill and width before the first token are dropped, as in the reference.
  CHECK(fmt("{:>8%H}") == "14");
  // Text outside braces is literal once braces are used.
  CHECK(fmt("{:%H} %M") == "14 %M");
  CHECK(fmt("{{{:%H}}}") == "{14}");
  CHECK(fmt("%-d/%-m") == "17/11");
}

TEST_CASE("Line breaks, capitalised names and plain text", "[clock]") {
  CHECK(fmt("{:%H:%M}\\n{:%d}") == "14:05\n17"); // Backslash-n typed into a field.
  CHECK(fmt("{:%H:%M}\n{:%d}") == "14:05\n17");
  CHECK(fmt("%~a") == "Tue");
  CHECK(fmt("just text") == "just text");
  CHECK(fmt("") == "");
  CHECK(fmt("100%%") == "100%");
}

TEST_CASE("An unusable format is shown as it is", "[clock]") {
  // The clock then shows the mistake, where it was made.
  CHECK(fmt("{:%H") == "{:%H");
  CHECK(fmt("{0:q}") == "{0:q}");
}

TEST_CASE("A clock in another zone", "[clock]") {
  CHECK(fmt("{:%H:%M %Z}", "Asia/Kathmandu") == "19:50 +0545");
  CHECK(fmt("{:%H:%M}", "Europe/Berlin") == "15:05");
  // An unknown zone falls back to the system's zone rather than failing.
  CHECK_FALSE(fmt("{:%H:%M}", "Not/AZone").empty());
}

TEST_CASE("Whether a format needs a tick every second", "[clock]") {
  CHECK_FALSE(time_format::shows_seconds("{:%H:%M}"));
  CHECK(time_format::shows_seconds("{:%H:%M:%S}"));
  CHECK(time_format::shows_seconds("%T"));
  CHECK(time_format::shows_seconds("%-S"));
  CHECK(time_format::shows_seconds("%OS"));
  CHECK(time_format::shows_seconds("%s"));
  CHECK_FALSE(time_format::shows_seconds("100%%S")); // "%%" is a literal percent sign.
  CHECK_FALSE(time_format::shows_seconds(""));
}

TEST_CASE("The vertical layout splits at colons and spaces", "[clock]") {
  CHECK(time_format::split_for_vertical("21:15") == "21\n15");
  CHECK(time_format::split_for_vertical("9:05 PM") == "9\n05\nPM");
  CHECK(time_format::split_for_vertical(" 21:15 ") == "21\n15");
  CHECK(time_format::split_for_vertical("04/05") == "04/05");
  CHECK(time_format::split_for_vertical("21::15") == "21\n15");
}
