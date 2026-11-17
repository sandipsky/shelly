#pragma once

#include "compositor/backend.hpp"

#include <optional>
#include <string>
#include <vector>

// What the workspaces widget shows, worked out from what the compositor reports
// (WS-10 to WS-18). Pure logic: no display, no compositor, so it can be tested (TEST-01).
namespace shelly::compositor {

  // WS-14: resolved in this order.
  enum class IndicatorState { Focused, Urgent, Occupied, Empty };

  // One indicator of the workspaces widget.
  struct Indicator {
    std::string label;   // What it shows when labels are on: a number, or one character (WS-18).
    std::string tooltip; // The workspace's full name, or its number.
    IndicatorState state = IndicatorState::Empty;
    int number = 0; // The slot number in Fixed mode; else the workspace's number, or 0.
    // The compositor's workspace behind it. Nothing for a Fixed slot whose workspace does
    // not exist yet: such a slot is empty by definition.
    std::optional<Workspace> workspace;

    bool operator==(const Indicator&) const = default;
  };

  struct ModelOptions {
    bool fixed = true; // WS-01: Fixed shows 1..count; Dynamic shows what the compositor reports.
    int count = 6;     // WS-02.
    // True where one numbering spans all outputs (Hyprland): workspace 3 is the same
    // workspace on every bar. False where each output counts its own (niri, Mango).
    bool global_numbers = false;
  };

  // The indicators for the bar on `output` (MON-02).
  //
  // Dynamic: that output's workspaces, in the compositor's order.
  // Fixed: slots 1 to count, always. A slot takes its state from the workspace with
  // that number on this output. Where numbers are global, a workspace on another
  // output still marks its slot occupied or urgent, but never focused: it is not
  // what this output shows.
  [[nodiscard]] std::vector<Indicator>
  build_indicators(const std::vector<Workspace>& workspaces, const std::string& output, const ModelOptions& options);

  // Whether any workspace on `output` is the one shown there. A list without one is a
  // moment between two compositor events, not a state worth drawing.
  [[nodiscard]] bool has_active_workspace(const std::vector<Workspace>& workspaces, const std::string& output);

  // WS-12: where a scroll step lands. `direction` is -1 for previous, +1 for next. It
  // steps through every indicator, empty ones included. Without wraparound it stops at
  // the ends (nothing is returned); with it, it wraps. With no focused indicator, "next"
  // is the first and "previous" the last.
  [[nodiscard]] std::optional<std::size_t>
  scroll_target(const std::vector<Indicator>& indicators, int direction, bool wrap);

} // namespace shelly::compositor
