#include "core/config/snapshot.hpp"
#include "support.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <string>

using namespace shelly::config;
using shelly::test::TempDir;
using shelly::test::write_file;

namespace {

  // The one problem reported for `key`; fails the test when there is none or several.
  const Problem& problem_for(const LoadResult& result, std::string_view key) {
    const Problem* found = nullptr;
    int count = 0;
    for (const Problem& problem : result.problems) {
      if (problem.key == key) {
        found = &problem;
        ++count;
      }
    }
    INFO("problems for " << key << ": " << count);
    REQUIRE(count == 1);
    return *found;
  }

} // namespace

TEST_CASE("an empty file is the defaults", "[config][load]") {
  const LoadResult result = load_text("");
  CHECK(result.parsed);
  CHECK(result.problems.empty());
  CHECK(result.snapshot == Snapshot{});
}

TEST_CASE("valid values are taken as written", "[config][load]") {
  const LoadResult result = load_text(R"(
[appearance]
font_family = "Inter"
system_font_size = 11

[bar]
thickness = 40
position = "left"
background_opacity = 0.85
color = "#1A1B26"
font_weight = 600
autohide = "smart"

[widget.workspaces]
type = "dynamic"
focused_color = "gnome:teal"

[widget.clock]
visible = false

[location]
name = "Kathmandu"
latitude = 27.7172
longitude = 85.324
custom_schedule = true
sunset = "18:45"

[power.plugged_in]
suspend_after = 3600
)");

  REQUIRE(result.parsed);
  CHECK(result.problems.empty());
  const Snapshot& snapshot = result.snapshot;
  CHECK(snapshot.get_string("appearance.font_family") == "Inter");
  CHECK(snapshot.get_int("appearance.system_font_size") == 11);
  CHECK(snapshot.get_int("bar.thickness") == 40);
  CHECK(snapshot.get_string("bar.position") == "left");
  CHECK(snapshot.get_number("bar.background_opacity") == 0.85);
  CHECK(snapshot.get_string("bar.color") == "#1A1B26");
  CHECK(snapshot.get_int("bar.font_weight") == 600);
  CHECK(snapshot.get_string("bar.autohide") == "smart");
  CHECK(snapshot.get_string("widget.workspaces.type") == "dynamic");
  CHECK(snapshot.get_string("widget.workspaces.focused_color") == "gnome:teal");
  CHECK_FALSE(snapshot.get_bool("widget.clock.visible"));
  CHECK(snapshot.get_string("location.name") == "Kathmandu");
  CHECK(snapshot.is_set("location.latitude"));
  CHECK(snapshot.get_number("location.latitude") == 27.7172);
  CHECK(snapshot.get_number("location.longitude") == 85.324);
  CHECK(snapshot.get_bool("location.custom_schedule"));
  CHECK(snapshot.get_string("location.sunset") == "18:45");
  CHECK(snapshot.get_int("power.plugged_in.suspend_after") == 3600);

  // What the file does not mention keeps its default.
  CHECK(snapshot.get_int("bar.font_size") == 13);
  CHECK(snapshot.get_string("location.sunrise") == "07:30");
}

TEST_CASE("an out-of-range value is clamped and reported with its position", "[config][load]") {
  // CFG-03, CFG-07.
  const LoadResult result = load_text("[bar]\nthickness = 100\nfont_size = 2\n");
  REQUIRE(result.parsed);
  CHECK(result.snapshot.get_int("bar.thickness") == 64);
  CHECK(result.snapshot.get_int("bar.font_size") == 9);
  REQUIRE(result.problems.size() == 2);

  const Problem& thickness = problem_for(result, "bar.thickness");
  CHECK(thickness.severity == Problem::Severity::Warning);
  CHECK(thickness.line == 2);
  CHECK(thickness.column == 13); // Where the value starts.
  CHECK(thickness.message == "100 is above the maximum 64; using 64");

  CHECK(problem_for(result, "bar.font_size").line == 3);
}

TEST_CASE("an unusable value is replaced by the default", "[config][load]") {
  const LoadResult result = load_text(R"(
[bar]
position = "middle"
thickness = "tall"
color = "blue"
font_weight = 450
)");
  REQUIRE(result.parsed);
  CHECK(result.snapshot.get_string("bar.position") == "top");
  CHECK(result.snapshot.get_int("bar.thickness") == 34);
  CHECK(result.snapshot.get_string("bar.color") == "#0B0B0E");
  CHECK(result.snapshot.get_int("bar.font_weight") == 500);
  CHECK(result.problems.size() == 4);
  CHECK(problem_for(result, "bar.position").line == 3);
  CHECK(problem_for(result, "bar.thickness").message == "expected an integer, got a string; using the default 34");
}

TEST_CASE("problems come out in file order", "[config][load]") {
  const LoadResult result = load_text("[widget.workspaces]\ncount = 99\n\n[bar]\nthickness = 1\nposition = 7\n");
  REQUIRE(result.problems.size() == 3);
  CHECK(result.problems[0].key == "widget.workspaces.count");
  CHECK(result.problems[0].line == 2);
  CHECK(result.problems[1].key == "bar.thickness");
  CHECK(result.problems[1].line == 5);
  CHECK(result.problems[2].key == "bar.position");
  CHECK(result.problems[2].line == 6);
}

TEST_CASE("values no setting could hold are reported, not crashed on", "[config][load]") {
  const LoadResult result = load_text(R"(
[bar]
thickness = { a = 1 }
start = ["launcher", 3]

[location]
sunrise = 07:30:00
)");
  REQUIRE(result.parsed);
  CHECK(result.snapshot.get_int("bar.thickness") == 34);
  CHECK(result.snapshot.get_string("location.sunrise") == "07:30");
  // TOML has its own time type; the setting wants a quoted "HH:MM".
  CHECK(problem_for(result, "location.sunrise").message.find("put it in quotes") != std::string::npos);
  CHECK(problem_for(result, "bar.thickness").message.find("a table") != std::string::npos);
  // The lane with a non-string entry is ignored as a whole; its default applies.
  CHECK(result.snapshot.get_list("bar.start") == StringList{"launcher", "workspaces", "active_window"});
}

TEST_CASE("unknown keys are warnings and do not stop the load", "[config][load]") {
  // A file written for a newer Shelly, or with a typo, still loads.
  const LoadResult result = load_text(R"(
top_level = 1

[bar]
thickness = 40
thikness = 50

[dock]
enabled = true

[widget.tray]
visible = true
)");
  REQUIRE(result.parsed);
  CHECK(result.snapshot.get_int("bar.thickness") == 40);
  REQUIRE(result.problems.size() == 4);

  CHECK(problem_for(result, "top_level").message == "unknown key; ignoring it");
  CHECK(problem_for(result, "bar.thikness").message == "unknown key; ignoring it");
  CHECK(problem_for(result, "bar.thikness").line == 6);
  // An unknown section is reported once, not once per key inside it.
  CHECK(problem_for(result, "dock").message == "unknown section; ignoring it");
  CHECK(problem_for(result, "widget.tray").message == "unknown section; ignoring it");
  for (const Problem& problem : result.problems) {
    CHECK(problem.severity == Problem::Severity::Warning);
  }
}

TEST_CASE("a value where a table belongs is reported", "[config][load]") {
  const LoadResult result = load_text("bar = 5\n");
  REQUIRE(result.parsed);
  CHECK(result.snapshot == Snapshot{});
  CHECK(problem_for(result, "bar").message == "expected a table of settings ([bar]); ignoring it");
}

TEST_CASE("a syntax error keeps nothing from the file", "[config][load]") {
  // CFG-03: a file that fails to parse must not replace the last good configuration.
  const LoadResult result = load_text("[bar]\nthickness = 40\nposition = \n");
  CHECK_FALSE(result.parsed);
  REQUIRE(result.problems.size() == 1);
  const Problem& problem = result.problems.front();
  CHECK(problem.severity == Problem::Severity::Error);
  CHECK(problem.key.empty());
  CHECK(problem.line == 3);
  CHECK(problem.message.starts_with("syntax error: "));
  // The half-read value is not applied.
  CHECK(result.snapshot.get_int("bar.thickness") == 34);
}

TEST_CASE("a widget in two lanes stays in the first", "[config][load]") {
  // WGT-01: each widget sits in exactly one lane.
  const LoadResult result = load_text(R"(
[bar]
start = ["launcher", "clock"]
center = ["clock", "workspaces"]
)");
  REQUIRE(result.parsed);
  CHECK(result.snapshot.get_list("bar.start") == StringList{"launcher", "clock", "active_window"});
  CHECK(result.snapshot.get_list("bar.center") == StringList{"workspaces"});

  const bool reported = std::ranges::any_of(result.problems, [](const Problem& problem) {
    return problem.key == "bar.center"
        && problem.line == 4
        && problem.message == "\"clock\" is already in bar.start; ignoring it here";
  });
  CHECK(reported);
}

TEST_CASE("a widget newer than the file takes its place without a word", "[config][load]") {
  // D291: lanes written before the GPU and Disk widgets existed are not a mistake. They
  // go where a new file has them, after RAM.
  const LoadResult result = load_text(
      "[bar]\nstart = [\"launcher\", \"workspaces\", \"active_window\"]\ncenter = [\"clock\"]\n"
      "end = [\"weather\", \"cpu\", \"ram\", \"wallpaper\", \"clipboard\", \"network\", \"bluetooth\", "
      "\"audio\", \"battery\", \"notifications\", \"session\"]\n"
  );
  REQUIRE(result.parsed);
  CHECK(result.problems.empty());
  const StringList& end = result.snapshot.get_list("bar.end");
  REQUIRE(end.size() == 13);
  CHECK(end[2] == "ram");
  CHECK(end[3] == "gpu");
  CHECK(end[4] == "disk");
  CHECK(end[5] == "wallpaper");
  CHECK_FALSE(result.snapshot.get_bool("widget.gpu.visible")); // Hidden until they are asked for.
  CHECK_FALSE(result.snapshot.get_bool("widget.disk.visible"));

  // Wherever RAM was moved to.
  const LoadResult moved = load_text(
      "[bar]\nstart = [\"cpu\", \"ram\", \"workspaces\"]\ncenter = [\"clock\", \"launcher\", \"active_window\"]\n"
      "end = [\"weather\", \"wallpaper\", \"clipboard\", \"network\", \"bluetooth\", \"audio\", \"battery\", "
      "\"notifications\", \"session\"]\n"
  );
  REQUIRE(moved.parsed);
  CHECK(moved.problems.empty());
  CHECK(moved.snapshot.get_list("bar.start") == StringList{"cpu", "ram", "gpu", "disk", "workspaces"});
  CHECK(moved.snapshot.get_list("bar.end").size() == 9);

  // A file from between the two: GPU is where the user dragged it, and Disk follows it.
  const LoadResult between = load_text(
      "[bar]\nstart = [\"launcher\", \"workspaces\", \"active_window\"]\ncenter = [\"clock\", \"gpu\"]\n"
      "end = [\"weather\", \"cpu\", \"ram\", \"wallpaper\", \"clipboard\", \"network\", \"bluetooth\", "
      "\"audio\", \"battery\", \"notifications\", \"session\"]\n"
  );
  REQUIRE(between.parsed);
  CHECK(between.problems.empty());
  CHECK(between.snapshot.get_list("bar.center") == StringList{"clock", "gpu", "disk"});
}

TEST_CASE("a widget in no lane goes back to its default lane", "[config][load]") {
  // Widgets cannot be removed (WGT-01); hiding one is what `visible` is for.
  const LoadResult result = load_text("[bar]\nstart = [\"workspaces\"]\ncenter = []\n");
  REQUIRE(result.parsed);
  CHECK(result.snapshot.get_list("bar.start") == StringList{"workspaces", "launcher", "active_window"});
  CHECK(result.snapshot.get_list("bar.center") == StringList{"clock"});

  std::size_t placed = 0;
  for (const WidgetInfo& widget : kWidgets) {
    for (const Lane lane : {Lane::Start, Lane::Center, Lane::End}) {
      const StringList& ids = result.snapshot.get_list(lane_key(lane));
      placed += static_cast<std::size_t>(std::ranges::count(ids, widget.id));
    }
  }
  CHECK(placed == kWidgets.size()); // Every widget exactly once.

  const bool reported = std::ranges::any_of(result.problems, [](const Problem& problem) {
    return problem.key == "bar.center" && problem.message == "\"clock\" is not in any lane; adding it to bar.center";
  });
  CHECK(reported);
}

TEST_CASE("the session actions always list all five", "[config][load]") {
  // SES-01: the list is an order, not a selection; hidden_actions does the hiding.
  const LoadResult result = load_text(R"(
[widget.session]
actions = ["shutdown", "lock"]
hidden_actions = ["suspend", "hibernate"]
)");
  REQUIRE(result.parsed);
  CHECK(
      result.snapshot.get_list("widget.session.actions")
      == StringList{"shutdown", "lock", "logout", "suspend", "reboot"}
  );
  CHECK(result.snapshot.get_list("widget.session.hidden_actions") == StringList{"suspend"});
}

TEST_CASE("a missing file means defaults and is not a problem", "[config][load]") {
  const TempDir dir;
  const LoadResult result = load_file(dir.path() / "shelly" / "config.toml");
  CHECK(result.parsed);
  CHECK(result.file_missing);
  CHECK(result.problems.empty());
  CHECK(result.snapshot == Snapshot{});
}

TEST_CASE("a file is read from disk", "[config][load]") {
  const TempDir dir;
  const std::filesystem::path file = dir.path() / "config.toml";
  write_file(file, "[bar]\nthickness = 48\n");

  const LoadResult result = load_file(file);
  CHECK(result.parsed);
  CHECK_FALSE(result.file_missing);
  CHECK(result.snapshot.get_int("bar.thickness") == 48);
}

TEST_CASE("problems print the way compilers print them", "[config][load]") {
  // CFG-07: line numbers, in a form editors can jump to.
  const std::filesystem::path file = "/home/u/.config/shelly/config.toml";
  CHECK(
      format_problem(
          {Problem::Severity::Warning, "bar.thickness", 12, 13, "100 is above the maximum 64; using 64"}, file
      )
      == "/home/u/.config/shelly/config.toml:12:13: warning: bar.thickness: 100 is above the maximum 64; using 64"
  );
  CHECK(
      format_problem({Problem::Severity::Error, "", 3, 1, "syntax error: oops"}, file)
      == "/home/u/.config/shelly/config.toml:3:1: error: syntax error: oops"
  );
  // No position known: the file alone.
  CHECK(
      format_problem({Problem::Severity::Error, "", 0, 0, "cannot read the file: Permission denied"}, file)
      == "/home/u/.config/shelly/config.toml: error: cannot read the file: Permission denied"
  );
}

TEST_CASE("snapshots report what changed between them", "[config][load]") {
  Snapshot before;
  Snapshot after;
  CHECK(before.changed_keys(after).empty());

  after.set("bar.thickness", std::int64_t{40});
  after.set("widget.clock.visible", false);
  CHECK(before.changed_keys(after) == std::vector<std::string>{"bar.thickness", "widget.clock.visible"});
  CHECK(before != after);

  CHECK_THROWS_AS(before.get("bar.nonsense"), std::out_of_range);
  CHECK_THROWS_AS(before.get_bool("bar.thickness"), std::bad_variant_access);
}
