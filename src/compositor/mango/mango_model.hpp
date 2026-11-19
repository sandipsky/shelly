#pragma once

#include "compositor/backend.hpp"

#include <string>
#include <string_view>
#include <vector>

// What Mango's IPC says, turned into Shelly's workspace list and focused window
// (docs/parity/compositor-mango.md). Mango has tags rather than workspaces: each tag of
// each monitor is one workspace, several can be in view at once, and every monitor has
// its own tag 1. Pure: fed reply lines, no I/O.
//
// Ported from Noctalia v5.5.0, src/compositors/mango/mango_workspace_backend.cpp.
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.
namespace shelly::compositor::mango {

  inline constexpr std::string_view kWatchRequest = "watch all-monitors\n";
  inline constexpr std::string_view kClientsRequest = "get all-clients\n";

  // `dispatch viewcrossmon,<tag>,<monitor>`, or `dispatch view,<tag>` without a monitor.
  [[nodiscard]] std::string view_tag_request(int tag, const std::string& monitor);

  // PWR-11: `dispatch sleep_monitor,<connector>` or `dispatch wakeup_monitor,<connector>`,
  // one output at a time, as the reference sends them.
  [[nodiscard]] std::string monitor_power_request(bool on, const std::string& connector);

  // Whether a reply is Mango's {"success":true}.
  [[nodiscard]] bool reply_is_success(const std::string& reply);

  class Model {
  public:
    // One line of the watch stream. True when it carried a monitor table.
    bool apply_monitors(std::string_view line);
    // The reply to `get all-clients`: which tags the focused clients are on.
    bool apply_clients(std::string_view reply);

    [[nodiscard]] bool has_monitors() const { return !monitors_.empty(); }

    [[nodiscard]] std::vector<Workspace> workspaces() const;
    [[nodiscard]] std::optional<Window> active_window() const;

  private:
    struct Tag {
      int index = 0;
      bool active = false;
      bool urgent = false;
      bool occupied = false;
    };
    struct Monitor {
      std::string name;
      bool selected = false;
      std::string client_id; // Its focused client, when it has one.
      std::string client_title;
      std::string client_app_id;
      std::vector<Tag> tags;
    };
    struct Client {
      std::string id;
      std::string monitor;
      std::vector<int> tags;
      bool focused = false;
    };

    [[nodiscard]] std::vector<Tag> visible_tags(const Monitor& monitor) const;
    [[nodiscard]] const Monitor* selected_monitor() const;

    std::vector<Monitor> monitors_;
    std::vector<Client> clients_;
  };

} // namespace shelly::compositor::mango
