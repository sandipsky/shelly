#pragma once

#include "compositor/backend.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// What Hyprland says over its sockets, turned into Shelly's workspace list
// (docs/parity/compositor-hyprland.md). Pure: it is fed reply texts and event names and
// does no I/O, so every rule here is unit-tested without a compositor.
//
// Ported from Noctalia v5.5.0, src/compositors/hyprland/hyprland_workspace_backend.cpp.
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.
namespace shelly::compositor::hyprland {

  // Hyprland has identified workspaces in three ways over time. Which one a session
  // speaks is detected from its first `j/workspaces` reply.
  enum class Schema {
    Unknown,
    LegacyId,       // An integer `id`; no `address`, no `type`.
    TypedIdentity,  // `address` and `type` of numbered, named or special; no `id`.
    NormalIdentity, // `address` and `type` of normal or special; a numbered one also has `id`.
  };

  enum class Kind { Numbered, Named, Special };

  // A workspace's identity. The key is unique and joins windows and monitors to
  // workspaces; the selector is what the dispatcher takes. They differ for legacy named
  // workspaces, whose negative ids are not valid dispatcher targets.
  struct Identity {
    Kind kind = Kind::Numbered;
    std::string key;
    std::string selector;
    int number = 0;                     // Above 0 for a numbered workspace.
    std::optional<long long> legacy_id; // The integer id, in the legacy schema.
  };

  // One socket2 line, "NAME>>DATA".
  struct Event {
    std::string name;
    std::string data;
  };

  [[nodiscard]] std::optional<Event> parse_event(std::string_view line);

  // Splits event data into `count` fields. Only the first count-1 commas split, so the
  // last field keeps its commas (a window title); missing fields are empty.
  [[nodiscard]] std::vector<std::string> split_arguments(std::string_view data, std::size_t count);

  // A window address as events and replies write it, hex with or without "0x", as
  // lower-case hex without the prefix. Nothing for anything else.
  [[nodiscard]] std::optional<std::string> normalize_address(std::string_view text);

  // Whether the session runs a Lua config, from the `j/status` reply. That decides
  // which of the two dispatcher syntaxes Hyprland understands.
  [[nodiscard]] bool config_is_lua(const std::string& status_reply);

  // The commands, in the syntax of the session's config language.
  [[nodiscard]] std::string dispatch_workspace(std::string_view selector, bool lua);
  // Ends the session (SES-06; docs/parity/session.md, "Log out").
  [[nodiscard]] std::string dispatch_exit(bool lua);
  [[nodiscard]] std::string dispatch_focus_monitor(std::string_view monitor, bool lua);
  // PWR-11: every monitor off or on (the reference's hyprland_output_backend.cpp).
  [[nodiscard]] std::string dispatch_dpms(bool on, bool lua);

  // Whether an event can change anything the model holds.
  [[nodiscard]] bool event_changes_model(std::string_view name);

  class Model {
  public:
    // Forgets everything, the detected schema included: after a disconnect.
    void reset();

    // Each takes a reply text. A reply that cannot be trusted (not JSON, mixed or
    // changed schema, a malformed workspace) is rejected: false is returned and the
    // last good state stays.
    bool apply_workspaces(const std::string& reply);
    void apply_rules(const std::string& reply);
    bool apply_monitors(const std::string& reply);
    bool apply_clients(const std::string& reply);

    // The `urgent` event: a window asks for attention.
    void mark_urgent(std::string_view address);

    // The `focusedmonv2` event names the monitor that now has focus.
    void set_focused_monitor(std::string name) {
      if (!name.empty()) {
        focused_monitor_ = std::move(name);
      }
    }

    // The list as Shelly shows it: special workspaces left out, persistent ones that do
    // not exist yet added, sorted. A workspace that is being shown stops being urgent.
    [[nodiscard]] std::vector<Workspace> workspaces();

    // The dispatcher selector for a workspace key; empty when the key is not known.
    [[nodiscard]] std::string selector_for(const std::string& key) const;

    [[nodiscard]] const std::string& focused_monitor() const { return focused_monitor_; }
    [[nodiscard]] Schema schema() const { return schema_; }

  private:
    struct Listed {
      Identity identity;
      std::string name;
      std::string monitor;
      std::uint64_t ordinal = 0;
    };
    struct Rule {
      Identity identity;
      std::string default_name;
      std::string monitor;
      bool persistent = false;
    };
    struct Client {
      std::string workspace_key;
      bool urgent = false;
    };

    Schema schema_ = Schema::Unknown;
    std::vector<Listed> listed_;
    std::vector<Rule> rules_;
    std::map<std::string, std::string> active_by_monitor_; // monitor name -> workspace key
    std::string focused_monitor_;
    std::map<std::string, Client> clients_; // address -> client
    std::set<std::string> urgent_before_known_;
    std::map<std::string, std::uint64_t> ordinals_;
    std::uint64_t next_ordinal_ = 1;
  };

} // namespace shelly::compositor::hyprland
