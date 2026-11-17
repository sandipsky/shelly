#include "compositor/backend.hpp"
#include "compositor/workspace_model.hpp"

#include <catch2/catch_test_macros.hpp>
#include <map>
#include <string>
#include <vector>

// TEST-01: "the workspace model (fixed and dynamic, scrolling with and without wraparound)".

using namespace shelly::compositor;

namespace {

  Workspace
  ws(std::string id, int number, std::string output, bool active = false, bool occupied = false, bool urgent = false,
     std::string name = {}) {
    Workspace workspace;
    workspace.id = std::move(id);
    workspace.number = number;
    workspace.name = std::move(name);
    workspace.output = std::move(output);
    workspace.active = active;
    workspace.focused = active;
    workspace.occupied = occupied;
    workspace.urgent = urgent;
    return workspace;
  }

  std::vector<std::string> labels(const std::vector<Indicator>& indicators) {
    std::vector<std::string> out;
    for (const Indicator& indicator : indicators) {
      out.push_back(indicator.label);
    }
    return out;
  }

  std::vector<IndicatorState> states(const std::vector<Indicator>& indicators) {
    std::vector<IndicatorState> out;
    for (const Indicator& indicator : indicators) {
      out.push_back(indicator.state);
    }
    return out;
  }

  using S = IndicatorState;

} // namespace

TEST_CASE("Dynamic shows this output's workspaces in the compositor's order", "[workspaces]") {
  const std::vector<Workspace> all = {
      ws("1", 1, "DP-1", true, true),
      ws("2", 2, "DP-1"),
      ws("3", 3, "HDMI-A-1", true),
      ws("4", 4, "DP-1", false, true, true),
  };
  ModelOptions options;
  options.fixed = false;

  const std::vector<Indicator> left = build_indicators(all, "DP-1", options);
  CHECK(labels(left) == std::vector<std::string>{"1", "2", "4"});
  CHECK(states(left) == std::vector<S>{S::Focused, S::Empty, S::Urgent});

  // MON-02: the other output has its own.
  const std::vector<Indicator> right = build_indicators(all, "HDMI-A-1", options);
  CHECK(labels(right) == std::vector<std::string>{"3"});
  CHECK(states(right) == std::vector<S>{S::Focused});
}

TEST_CASE("Fixed always shows 1 to N, existing or not", "[workspaces]") {
  // WS-10: workspace 3 has never been opened; 5 is beyond the list the compositor knows.
  const std::vector<Workspace> all = {
      ws("1", 1, "DP-1", false, true),
      ws("2", 2, "DP-1", true, true),
      ws("4", 4, "DP-1", false, false, true),
  };
  ModelOptions options;
  options.fixed = true;
  options.count = 5;

  const std::vector<Indicator> indicators = build_indicators(all, "DP-1", options);
  CHECK(labels(indicators) == std::vector<std::string>{"1", "2", "3", "4", "5"});
  CHECK(states(indicators) == std::vector<S>{S::Occupied, S::Focused, S::Empty, S::Urgent, S::Empty});
  CHECK_FALSE(indicators[2].workspace.has_value()); // Switched to by number (WS-11).
  CHECK(indicators[2].number == 3);
  CHECK(indicators[1].workspace->id == "2");
}

TEST_CASE("Fixed with one numbering across outputs", "[workspaces]") {
  // Hyprland: workspace 2 lives on the other monitor. It is occupied, but this output
  // does not show it, so it is not drawn as focused here.
  const std::vector<Workspace> all = {
      ws("1", 1, "DP-1", true, true),
      ws("2", 2, "HDMI-A-1", true, true),
  };
  ModelOptions options;
  options.fixed = true;
  options.count = 3;

  options.global_numbers = true;
  CHECK(states(build_indicators(all, "DP-1", options)) == std::vector<S>{S::Focused, S::Occupied, S::Empty});

  // Per-output numbering (niri, Mango): the other output's 2 is not this output's 2.
  options.global_numbers = false;
  CHECK(states(build_indicators(all, "DP-1", options)) == std::vector<S>{S::Focused, S::Empty, S::Empty});
}

TEST_CASE("State is resolved focused, urgent, occupied, empty", "[workspaces]") {
  // WS-14.
  ModelOptions options;
  options.fixed = false;
  const std::vector<Workspace> all = {
      ws("a", 1, "", true, true, true),
      ws("b", 2, "", false, true, true),
      ws("c", 3, "", false, true),
      ws("d", 4, ""),
  };
  CHECK(states(build_indicators(all, "", options)) == std::vector<S>{S::Focused, S::Urgent, S::Occupied, S::Empty});
}

TEST_CASE("Labels are numbers, else the first character of a name", "[workspaces]") {
  // WS-18.
  ModelOptions options;
  options.fixed = false;
  const std::vector<Workspace> all = {
      ws("x", 7, ""),
      ws("name:web", 0, "", false, false, false, "web"),
      ws("name:2:mail", 0, "", false, false, false, "2:mail"),
      ws("name:emoji", 0, "", false, false, false, "\xC3\xA9t\xC3\xA9"),
      ws("anon", 0, ""),
  };
  const std::vector<Indicator> indicators = build_indicators(all, "", options);
  CHECK(labels(indicators) == std::vector<std::string>{"7", "w", "2", "\xC3\xA9", "5"});
  // The tooltip carries the full name where the label does not.
  CHECK(indicators[1].tooltip == "web");
  CHECK(indicators[0].tooltip == "Workspace 7");
}

TEST_CASE("A list without an active workspace is noticed", "[workspaces]") {
  CHECK(has_active_workspace({ws("1", 1, "DP-1", true)}, "DP-1"));
  CHECK_FALSE(has_active_workspace({ws("1", 1, "DP-1"), ws("2", 2, "HDMI-A-1", true)}, "DP-1"));
}

TEST_CASE("Scroll steps through every indicator and stops at the ends", "[workspaces][scroll]") {
  // WS-12, WS-04 off.
  ModelOptions options;
  options.fixed = true;
  options.count = 4;
  const std::vector<Indicator> on_first = build_indicators({ws("1", 1, "", true)}, "", options);
  const std::vector<Indicator> on_last = build_indicators({ws("4", 4, "", true)}, "", options);
  const std::vector<Indicator> on_second = build_indicators({ws("2", 2, "", true)}, "", options);

  CHECK(scroll_target(on_second, 1, false) == 2u);  // Next, an empty one included.
  CHECK(scroll_target(on_second, -1, false) == 0u); // Previous.
  CHECK_FALSE(scroll_target(on_first, -1, false).has_value());
  CHECK_FALSE(scroll_target(on_last, 1, false).has_value());
}

TEST_CASE("Scroll wraps around when asked to", "[workspaces][scroll]") {
  // WS-04 on.
  ModelOptions options;
  options.fixed = true;
  options.count = 4;
  const std::vector<Indicator> on_first = build_indicators({ws("1", 1, "", true)}, "", options);
  const std::vector<Indicator> on_last = build_indicators({ws("4", 4, "", true)}, "", options);
  CHECK(scroll_target(on_first, -1, true) == 3u);
  CHECK(scroll_target(on_last, 1, true) == 0u);

  // A single workspace has nowhere to go.
  options.count = 1;
  CHECK_FALSE(scroll_target(build_indicators({ws("1", 1, "", true)}, "", options), 1, true).has_value());
}

TEST_CASE("Scroll with nothing focused starts at an end", "[workspaces][scroll]") {
  ModelOptions options;
  options.fixed = true;
  options.count = 3;
  const std::vector<Indicator> none = build_indicators({}, "", options);
  CHECK(scroll_target(none, 1, false) == 0u);
  CHECK(scroll_target(none, -1, false) == 2u);
  CHECK_FALSE(scroll_target({}, 1, true).has_value());
}

TEST_CASE("The backend is chosen from the environment", "[compositor]") {
  // ARCH-12.
  static std::map<std::string, std::string> environment;
  const auto lookup = [](const char* name) -> const char* {
    const auto found = environment.find(name);
    return found == environment.end() ? nullptr : found->second.c_str();
  };

  environment = {};
  CHECK(detect(lookup) == Kind::Generic);
  environment = {{"HYPRLAND_INSTANCE_SIGNATURE", "abc"}};
  CHECK(detect(lookup) == Kind::Hyprland);
  environment = {{"NIRI_SOCKET", "/run/user/1000/niri.sock"}};
  CHECK(detect(lookup) == Kind::Niri);
  environment = {{"MANGO_INSTANCE_SIGNATURE", "/run/user/1000/mango.sock"}};
  CHECK(detect(lookup) == Kind::Mango);
  environment = {{"HYPRLAND_INSTANCE_SIGNATURE", ""}};
  CHECK(detect(lookup) == Kind::Generic); // Empty is not set.
  // Nested sessions inherit the outer compositor's variables; niri is asked first.
  environment = {{"HYPRLAND_INSTANCE_SIGNATURE", "abc"}, {"NIRI_SOCKET", "/tmp/n.sock"}};
  CHECK(detect(lookup) == Kind::Niri);
  CHECK(kind_name(Kind::Mango) == "mango");
}
