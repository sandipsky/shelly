#include "compositor/workspace_model.hpp"

#include <algorithm>
#include <format>

namespace shelly::compositor {

  namespace {

    // A workspace belongs to a bar's output when it names that output, or when either
    // side does not know its output (a compositor that does not report them).
    bool on_output(const Workspace& workspace, const std::string& output) {
      return output.empty() || workspace.output.empty() || workspace.output == output;
    }

    // The leading digits of a text as a number above zero, or 0.
    int leading_number(const std::string& text) {
      int value = 0;
      std::size_t digits = 0;
      for (const char c : text) {
        if (c < '0' || c > '9' || digits >= 6) {
          break;
        }
        value = value * 10 + (c - '0');
        ++digits;
      }
      return digits > 0 ? value : 0;
    }

    // The first character of a UTF-8 text, whole.
    std::string first_character(const std::string& text) {
      if (text.empty()) {
        return {};
      }
      const auto lead = static_cast<unsigned char>(text.front());
      std::size_t length = 1;
      if (lead >= 0xF0) {
        length = 4;
      } else if (lead >= 0xE0) {
        length = 3;
      } else if (lead >= 0xC0) {
        length = 2;
      }
      return text.substr(0, std::min(length, text.size()));
    }

    // WS-18, with the reference's order (docs/parity/workspaces.md, "Labels"): the
    // number; else the number a name starts with; else the name's first character;
    // else the position in the widget.
    std::string label_for(const Workspace& workspace, std::size_t position) {
      if (workspace.number > 0) {
        return std::format("{}", workspace.number);
      }
      if (const int from_name = leading_number(workspace.name); from_name > 0) {
        return std::format("{}", from_name);
      }
      if (!workspace.name.empty()) {
        return first_character(workspace.name);
      }
      return std::format("{}", position + 1);
    }

    // The full name where there is one that says more than the number; else the number.
    std::string tooltip_for(const Workspace& workspace, const std::string& label) {
      if (!workspace.name.empty() && workspace.name != label) {
        return workspace.name;
      }
      return std::format("Workspace {}", label);
    }

    // WS-14. `shown_here` is false for a workspace that lives on another output.
    IndicatorState state_of(const Workspace& workspace, bool shown_here) {
      if (shown_here && workspace.active) {
        return IndicatorState::Focused;
      }
      if (workspace.urgent) {
        return IndicatorState::Urgent;
      }
      if (workspace.occupied) {
        return IndicatorState::Occupied;
      }
      return IndicatorState::Empty;
    }

  } // namespace

  std::vector<Indicator>
  build_indicators(const std::vector<Workspace>& workspaces, const std::string& output, const ModelOptions& options) {
    std::vector<Indicator> indicators;

    if (!options.fixed) {
      for (const Workspace& workspace : workspaces) {
        if (!on_output(workspace, output)) {
          continue;
        }
        Indicator indicator;
        indicator.label = label_for(workspace, indicators.size());
        indicator.tooltip = tooltip_for(workspace, indicator.label);
        indicator.state = state_of(workspace, true);
        indicator.number = workspace.number;
        indicator.workspace = workspace;
        indicators.push_back(std::move(indicator));
      }
      return indicators;
    }

    const int count = std::max(options.count, 0);
    indicators.reserve(static_cast<std::size_t>(count));
    for (int number = 1; number <= count; ++number) {
      // This output's own workspace with that number first; then, where one numbering
      // spans all outputs, the workspace with that number wherever it is.
      const Workspace* match = nullptr;
      bool shown_here = false;
      for (const Workspace& workspace : workspaces) {
        if (workspace.number != number) {
          continue;
        }
        if (on_output(workspace, output)) {
          match = &workspace;
          shown_here = true;
          break;
        }
        if (options.global_numbers && match == nullptr) {
          match = &workspace;
        }
      }

      Indicator indicator;
      indicator.number = number;
      indicator.label = std::format("{}", number);
      if (match != nullptr) {
        indicator.tooltip = tooltip_for(*match, indicator.label);
        indicator.state = state_of(*match, shown_here);
        indicator.workspace = *match;
      } else {
        // The compositor does not report it: empty, and not urgent.
        indicator.tooltip = std::format("Workspace {}", number);
        indicator.state = IndicatorState::Empty;
      }
      indicators.push_back(std::move(indicator));
    }
    return indicators;
  }

  bool has_active_workspace(const std::vector<Workspace>& workspaces, const std::string& output) {
    return std::ranges::any_of(workspaces, [&output](const Workspace& workspace) {
      return workspace.active && on_output(workspace, output);
    });
  }

  std::optional<std::size_t> scroll_target(const std::vector<Indicator>& indicators, int direction, bool wrap) {
    if (indicators.empty() || direction == 0) {
      return std::nullopt;
    }
    const bool forward = direction > 0;
    const auto focused = std::ranges::find(indicators, IndicatorState::Focused, &Indicator::state);
    if (focused == indicators.end()) {
      return forward ? std::size_t{0} : indicators.size() - 1;
    }

    const auto current = static_cast<std::size_t>(std::distance(indicators.begin(), focused));
    if (forward) {
      if (current + 1 < indicators.size()) {
        return current + 1;
      }
      return wrap && indicators.size() > 1 ? std::optional<std::size_t>{0} : std::nullopt;
    }
    if (current > 0) {
      return current - 1;
    }
    return wrap && indicators.size() > 1 ? std::optional<std::size_t>{indicators.size() - 1} : std::nullopt;
  }

} // namespace shelly::compositor
