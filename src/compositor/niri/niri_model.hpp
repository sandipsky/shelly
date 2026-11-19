#pragma once

#include "compositor/backend.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// What niri's event stream says, turned into Shelly's workspace list and focused window
// (docs/parity/compositor-niri.md). Pure: it is fed one line at a time and does no I/O.
//
// The parsing rules are ported from Noctalia v5.5.0,
// src/compositors/niri/niri_workspace_backend.cpp.
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.
namespace shelly::compositor::niri {

  // The request that turns a connection into an event stream: the JSON string, quotes included.
  inline constexpr std::string_view kEventStreamRequest = "\"EventStream\"\n";

  // The JSON of an action request, one line: {"Action":{...}}.
  [[nodiscard]] std::string focus_workspace_request(std::uint64_t id);
  [[nodiscard]] std::string maximize_column_request();
  [[nodiscard]] std::string close_window_request();
  // Ends the session without niri's own confirmation dialog (SES-06).
  [[nodiscard]] std::string quit_request();
  // PWR-11: PowerOffMonitors or PowerOnMonitors, as the reference sends them.
  [[nodiscard]] std::string power_monitors_request(bool on);

  // Whether a reply is niri's {"Ok":...}.
  [[nodiscard]] bool reply_is_ok(const std::string& reply);

  class Model {
  public:
    enum class Result { Unchanged, Changed, Error };

    // One line of the event stream. Error is niri's {"Err":...}: the stream is unusable.
    Result apply(std::string_view line);

    // Whether a full workspace list has arrived yet.
    [[nodiscard]] bool has_workspaces() const { return has_workspaces_; }

    // Per output, in niri's order (its index on that output).
    [[nodiscard]] std::vector<Workspace> workspaces() const;
    [[nodiscard]] std::optional<Window> active_window() const;

    // The niri id of a workspace from workspaces(); nothing for one that is unknown.
    [[nodiscard]] std::optional<std::uint64_t> workspace_id(const std::string& id) const;

    // Unknown until niri first says.
    [[nodiscard]] std::optional<bool> overview_open() const { return overview_open_; }

  private:
    struct WorkspaceState {
      std::uint64_t id = 0;
      int idx = 0;
      std::string name;
      std::string output;
      bool active = false;
      bool focused = false;
      bool urgent = false;
    };
    struct WindowState {
      std::optional<std::uint64_t> workspace_id;
      std::string app_id;
      std::string title;
    };

    void merge_window(std::uint64_t id, const void* object);

    std::map<std::uint64_t, WorkspaceState> workspaces_;
    std::map<std::uint64_t, WindowState> windows_;
    std::optional<std::uint64_t> focused_window_;
    std::optional<bool> overview_open_;
    bool has_workspaces_ = false;
  };

} // namespace shelly::compositor::niri
