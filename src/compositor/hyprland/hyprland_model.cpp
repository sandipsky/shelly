#include "compositor/hyprland/hyprland_model.hpp"

#include <algorithm>
#include <charconv>
#include <climits>
#include <format>
#include <nlohmann/json.hpp>

namespace shelly::compositor::hyprland {

  namespace {

    using json = nlohmann::json;

    json parse(const std::string& text) { return json::parse(text, nullptr, false); }

    std::string string_field(const json& object, const char* key) {
      const auto found = object.find(key);
      return found != object.end() && found->is_string() ? found->get<std::string>() : std::string{};
    }

    std::optional<bool> bool_field(const json& object, const char* key) {
      const auto found = object.find(key);
      if (found != object.end() && found->is_boolean()) {
        return found->get<bool>();
      }
      return std::nullopt;
    }

    // A whole decimal integer, nothing else.
    std::optional<long long> parse_integer(std::string_view text) {
      if (text.empty()) {
        return std::nullopt;
      }
      long long value = 0;
      const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
      if (error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
      }
      return value;
    }

    int as_number(long long value) { return value > 0 && value <= INT_MAX ? static_cast<int>(value) : 0; }

    bool is_special_name(const std::string& name) { return name == "special" || name.starts_with("special:"); }

    // A workspace object under one schema (docs/parity/compositor-hyprland.md, 6.2).
    std::optional<Identity> parse_identity(const json& object, Schema schema) {
      if (!object.is_object()) {
        return std::nullopt;
      }
      Identity identity;

      if (schema == Schema::LegacyId) {
        if (object.contains("address") || object.contains("type")) {
          return std::nullopt;
        }
        const auto id = object.find("id");
        if (id == object.end() || !id->is_number_integer()) {
          return std::nullopt;
        }
        const long long value = id->get<long long>();
        const std::string name = string_field(object, "name");
        identity.legacy_id = value;
        identity.key = std::format("{}", value);
        if (value >= 0) {
          identity.kind = Kind::Numbered;
          identity.selector = identity.key;
          identity.number = as_number(value);
        } else if (is_special_name(name)) {
          identity.kind = Kind::Special;
          identity.selector = name;
        } else {
          // A negative id is not a valid dispatcher target: a named workspace goes by its name.
          identity.kind = Kind::Named;
          identity.selector = name.empty() ? std::string{} : "name:" + name;
        }
        return identity;
      }

      if (schema == Schema::Unknown) {
        return std::nullopt;
      }
      const std::string address = string_field(object, "address");
      const std::string type = string_field(object, "type");
      if (address.empty()) {
        return std::nullopt;
      }

      if (type == "special") {
        if (object.contains("id")) {
          return std::nullopt;
        }
        identity.kind = Kind::Special;
        identity.key = address;
        identity.selector = address;
        return identity;
      }

      if (schema == Schema::TypedIdentity) {
        if (object.contains("id")) {
          return std::nullopt;
        }
        if (type == "numbered") {
          const std::optional<long long> number = parse_integer(address);
          if (!number || *number <= 0) {
            return std::nullopt;
          }
          identity.kind = Kind::Numbered;
          identity.key = address;
          identity.selector = address;
          identity.number = as_number(*number);
          return identity;
        }
        if (type == "named") {
          identity.kind = Kind::Named;
          identity.key = "name:" + address;
          identity.selector = identity.key;
          return identity;
        }
        return std::nullopt;
      }

      // NormalIdentity.
      if (type != "normal") {
        return std::nullopt;
      }
      const auto id = object.find("id");
      if (id == object.end()) {
        identity.kind = Kind::Named;
        identity.key = "name:" + address;
        identity.selector = identity.key;
        return identity;
      }
      if (!id->is_number_integer()) {
        return std::nullopt;
      }
      const long long value = id->get<long long>();
      if (value <= 0 || value > INT32_MAX || std::format("{}", value) != address) {
        return std::nullopt;
      }
      identity.kind = Kind::Numbered;
      identity.key = address;
      identity.selector = address;
      identity.number = as_number(value);
      return identity;
    }

    // A workspace object inside another reply (a monitor's active workspace, a client's
    // workspace): the session's schema first, then any other that reads it.
    std::optional<Identity> parse_nested_identity(const json& object, Schema schema) {
      if (std::optional<Identity> identity = parse_identity(object, schema)) {
        return identity;
      }
      for (const Schema other : {Schema::LegacyId, Schema::TypedIdentity, Schema::NormalIdentity}) {
        if (other != schema) {
          if (std::optional<Identity> identity = parse_identity(object, other)) {
            return identity;
          }
        }
      }
      return std::nullopt;
    }

    // Exactly one schema must read every object of the reply.
    Schema detect_schema(const json& array) {
      Schema found = Schema::Unknown;
      for (const Schema schema : {Schema::LegacyId, Schema::TypedIdentity, Schema::NormalIdentity}) {
        const bool all = std::ranges::all_of(array, [schema](const json& object) {
          return parse_identity(object, schema).has_value();
        });
        if (!all) {
          continue;
        }
        if (found != Schema::Unknown) {
          return Schema::Unknown; // Ambiguous.
        }
        found = schema;
      }
      return found;
    }

  } // namespace

  // ---- Free functions ----------------------------------------------------------------------------

  std::optional<Event> parse_event(std::string_view line) {
    const std::size_t split = line.find(">>");
    if (split == std::string_view::npos) {
      return std::nullopt;
    }
    return Event{std::string{line.substr(0, split)}, std::string{line.substr(split + 2)}};
  }

  std::vector<std::string> split_arguments(std::string_view data, std::size_t count) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    for (std::size_t i = 0; i + 1 < count; ++i) {
      const std::size_t comma = data.find(',', start);
      if (comma == std::string_view::npos) {
        break;
      }
      fields.emplace_back(data.substr(start, comma - start));
      start = comma + 1;
    }
    if (start <= data.size()) {
      fields.emplace_back(data.substr(start));
    }
    while (fields.size() < count) {
      fields.emplace_back();
    }
    return fields;
  }

  std::optional<std::string> normalize_address(std::string_view text) {
    if (text.starts_with("0x") || text.starts_with("0X")) {
      text.remove_prefix(2);
    }
    if (text.empty() || text.size() > 16) {
      return std::nullopt;
    }
    std::string out;
    for (const char c : text) {
      if (c >= '0' && c <= '9') {
        out.push_back(c);
      } else if (c >= 'a' && c <= 'f') {
        out.push_back(c);
      } else if (c >= 'A' && c <= 'F') {
        out.push_back(static_cast<char>(c - 'A' + 'a'));
      } else {
        return std::nullopt;
      }
    }
    // One address, one spelling: leading zeros are not significant.
    const std::size_t first = out.find_first_not_of('0');
    return first == std::string::npos ? std::string{"0"} : out.substr(first);
  }

  bool config_is_lua(const std::string& status_reply) {
    const json status = parse(status_reply);
    return status.is_object() && string_field(status, "configProvider") == "lua";
  }

  std::string dispatch_workspace(std::string_view selector, bool lua) {
    return lua ? std::format("dispatch hl.dsp.focus({{workspace = \"{}\"}})", selector)
               : std::format("dispatch workspace {}", selector);
  }

  std::string dispatch_exit(bool lua) { return lua ? "dispatch hl.dsp.exit()" : "dispatch exit"; }

  std::string dispatch_focus_monitor(std::string_view monitor, bool lua) {
    return lua ? std::format("dispatch hl.dsp.focus({{ monitor = \"{}\" }})", monitor)
               : std::format("dispatch focusmonitor {}", monitor);
  }

  std::string dispatch_dpms(bool on, bool lua) {
    if (lua) {
      return std::format("dispatch hl.dsp.dpms({{ action = \"{}\"}})", on ? "enable" : "disable");
    }
    return on ? "dispatch dpms on" : "dispatch dpms off";
  }

  bool event_changes_model(std::string_view name) {
    constexpr std::string_view kEvents[] = {
        "configreloaded",     "focusedmonv2",    "workspacev2",
        "activespecial",      "activespecialv2", "createworkspacev2",
        "destroyworkspacev2", "renameworkspace", "changeworkspaceid",
        "moveworkspacev2",    "openwindow",      "closewindow",
        "movewindowv2",       "urgent",
    };
    if (std::ranges::find(kEvents, name) != std::end(kEvents)) {
      return true;
    }
    // Monitor hotplug: the workspaces move with their monitors.
    return name.starts_with("monitoradded") || name.starts_with("monitorremoved");
  }

  // ---- Model ---------------------------------------------------------------------------------------

  void Model::reset() { *this = Model{}; }

  bool Model::apply_workspaces(const std::string& reply) {
    const json array = parse(reply);
    if (!array.is_array()) {
      return false;
    }
    if (array.empty() && schema_ == Schema::Unknown) {
      return false; // Nothing to learn the schema from.
    }
    if (!array.empty()) {
      const Schema detected = detect_schema(array);
      if (detected == Schema::Unknown) {
        return false;
      }
      // A schema that changes on a live connection is not trusted.
      if (schema_ != Schema::Unknown && detected != schema_) {
        return false;
      }
      schema_ = detected;
    }

    std::vector<Listed> listed;
    for (const json& object : array) {
      std::optional<Identity> identity = parse_identity(object, schema_);
      if (!identity) {
        return false;
      }
      Listed entry;
      entry.identity = std::move(*identity);
      entry.name = string_field(object, "name");
      entry.monitor = string_field(object, "monitor");
      // An ordinal when first seen, kept across refreshes: the newest named workspace sorts first.
      const std::string ordinal_key = entry.identity.kind == Kind::Named ? entry.identity.selector : entry.identity.key;
      const auto [found, inserted] = ordinals_.emplace(ordinal_key, next_ordinal_);
      if (inserted) {
        ++next_ordinal_;
      }
      entry.ordinal = found->second;
      listed.push_back(std::move(entry));
    }
    listed_ = std::move(listed);
    return true;
  }

  void Model::apply_rules(const std::string& reply) {
    const json array = parse(reply);
    if (!array.is_array()) {
      return;
    }
    std::vector<Rule> rules;
    for (const json& object : array) {
      if (!object.is_object() || !bool_field(object, "enabled").value_or(true)) {
        continue;
      }
      const std::string target = string_field(object, "workspaceString");
      Rule rule;
      if (const std::optional<long long> number = parse_integer(target); number && *number > 0) {
        rule.identity.kind = Kind::Numbered;
        rule.identity.key = target;
        rule.identity.selector = target;
        rule.identity.number = as_number(*number);
      } else if (target.starts_with("name:") && target.size() > 5) {
        // A distinct key per named rule (the reference gives them all -1 in the legacy
        // schema, which makes them collide).
        rule.identity.kind = Kind::Named;
        rule.identity.key = target;
        rule.identity.selector = target;
      } else {
        continue; // Selectors such as r[1-5] and special workspaces are not listed.
      }
      rule.default_name = string_field(object, "defaultName");
      rule.monitor = string_field(object, "monitor");
      rule.persistent = bool_field(object, "persistent").value_or(false);
      rules.push_back(std::move(rule));
    }
    rules_ = std::move(rules);
  }

  bool Model::apply_monitors(const std::string& reply) {
    const json array = parse(reply);
    if (!array.is_array()) {
      return false;
    }
    std::map<std::string, std::string> active;
    std::string focused;
    for (const json& object : array) {
      if (!object.is_object()) {
        continue;
      }
      const std::string name = string_field(object, "name");
      if (name.empty()) {
        continue;
      }
      if (const auto workspace = object.find("activeWorkspace"); workspace != object.end()) {
        std::optional<Identity> identity = parse_nested_identity(*workspace, schema_);
        if (!identity) {
          return false; // Malformed: keep the old picture.
        }
        active[name] = identity->key;
      }
      if (focused.empty() && bool_field(object, "focused").value_or(false)) {
        focused = name;
      }
    }

    // A workspace that has just come into view stops being urgent; one that was already
    // in view when it turned urgent stays urgent until it is switched to again.
    for (const auto& [monitor, key] : active) {
      const auto before = active_by_monitor_.find(monitor);
      if (before != active_by_monitor_.end() && before->second == key) {
        continue;
      }
      for (auto& [address, client] : clients_) {
        if (client.workspace_key == key) {
          client.urgent = false;
        }
      }
    }

    active_by_monitor_ = std::move(active);
    if (!focused.empty()) {
      focused_monitor_ = std::move(focused);
    }
    return true;
  }

  bool Model::apply_clients(const std::string& reply) {
    const json array = parse(reply);
    if (!array.is_array()) {
      return false;
    }
    std::map<std::string, Client> clients;
    for (const json& object : array) {
      if (!object.is_object()) {
        continue;
      }
      std::optional<std::string> address;
      if (const auto field = object.find("address"); field != object.end()) {
        if (field->is_string()) {
          address = normalize_address(field->get<std::string>());
        } else if (field->is_number_unsigned()) {
          address = std::format("{:x}", field->get<std::uint64_t>());
        }
      }
      if (!address) {
        continue;
      }
      Client client;
      if (const auto workspace = object.find("workspace"); workspace != object.end()) {
        std::optional<Identity> identity = parse_nested_identity(*workspace, schema_);
        if (!identity) {
          return false; // Malformed: keep the old window list.
        }
        client.workspace_key = identity->key;
      }
      // The reply's own urgency wins; without one, what was known before is kept.
      if (const std::optional<bool> urgent = bool_field(object, "urgent")) {
        client.urgent = *urgent;
      } else if (const auto previous = clients_.find(*address); previous != clients_.end()) {
        client.urgent = previous->second.urgent;
      } else {
        client.urgent = urgent_before_known_.contains(*address);
      }
      clients.emplace(*address, std::move(client));
    }
    for (const auto& [address, client] : clients) {
      urgent_before_known_.erase(address);
    }
    clients_ = std::move(clients);
    return true;
  }

  void Model::mark_urgent(std::string_view address) {
    const std::optional<std::string> normalized = normalize_address(address);
    if (!normalized) {
      return;
    }
    if (const auto found = clients_.find(*normalized); found != clients_.end()) {
      found->second.urgent = true;
    } else {
      urgent_before_known_.insert(*normalized); // Applied when the window list arrives.
    }
  }

  std::vector<Workspace> Model::workspaces() {
    struct Sortable {
      Workspace workspace;
      Identity identity;
      std::uint64_t ordinal = 0;
    };
    std::vector<Sortable> items;

    const auto rule_for = [this](const Identity& identity) -> const Rule* {
      for (const Rule& rule : rules_) {
        if (!identity.selector.empty() && rule.identity.selector == identity.selector) {
          return &rule;
        }
      }
      return nullptr;
    };
    const auto fill_state = [this](Workspace& workspace) {
      const auto active = active_by_monitor_.find(workspace.output);
      workspace.active =
          !workspace.output.empty() && active != active_by_monitor_.end() && active->second == workspace.id;
      workspace.focused = workspace.active && workspace.output == focused_monitor_;
      for (const auto& [address, client] : clients_) {
        if (client.workspace_key == workspace.id) {
          workspace.occupied = true;
          workspace.urgent = workspace.urgent || client.urgent;
        }
      }
    };

    for (const Listed& entry : listed_) {
      if (entry.identity.kind == Kind::Special) {
        continue; // Scratchpads are not workspaces to switch between.
      }
      Sortable item;
      item.identity = entry.identity;
      item.ordinal = entry.ordinal;
      Workspace& workspace = item.workspace;
      workspace.id = entry.identity.key;
      workspace.number = entry.identity.number;
      workspace.name = entry.name;
      workspace.output = entry.monitor;
      // A rule's default name stands in for a numbered workspace's bare number.
      if (const Rule* rule = rule_for(entry.identity); rule != nullptr
          && !rule->default_name.empty()
          && entry.identity.kind == Kind::Numbered
          && (workspace.name.empty() || workspace.name == std::format("{}", workspace.number))) {
        workspace.name = rule->default_name;
      }
      fill_state(workspace);
      items.push_back(std::move(item));
    }

    // Persistent workspaces are listed before they exist, on the monitor their rule names.
    for (const Rule& rule : rules_) {
      if (!rule.persistent || rule.monitor.empty()) {
        continue;
      }
      const bool exists = std::ranges::any_of(listed_, [&rule](const Listed& entry) {
        return entry.identity.selector == rule.identity.selector;
      });
      if (exists) {
        continue;
      }
      Sortable item;
      item.identity = rule.identity;
      const auto [found, inserted] = ordinals_.emplace(rule.identity.selector, next_ordinal_);
      if (inserted) {
        ++next_ordinal_;
      }
      item.ordinal = found->second;
      Workspace& workspace = item.workspace;
      workspace.id = rule.identity.key;
      workspace.number = rule.identity.number;
      workspace.name = !rule.default_name.empty() ? rule.default_name
          : rule.identity.kind == Kind::Named     ? rule.identity.selector.substr(5)
                                                  : std::string{};
      workspace.output = rule.monitor;
      fill_state(workspace);
      items.push_back(std::move(item));
    }

    // Legacy ids: ascending, so named (negative) ones first. Otherwise named ones first,
    // newest first, then numbered ones by number.
    std::ranges::stable_sort(items, [](const Sortable& a, const Sortable& b) {
      if (a.identity.legacy_id && b.identity.legacy_id) {
        return *a.identity.legacy_id < *b.identity.legacy_id;
      }
      if (a.identity.kind != b.identity.kind) {
        return a.identity.kind == Kind::Named;
      }
      if (a.identity.kind == Kind::Named) {
        if (a.ordinal != b.ordinal) {
          return a.ordinal > b.ordinal;
        }
        return a.identity.key < b.identity.key;
      }
      if (a.identity.number != b.identity.number) {
        return a.identity.number < b.identity.number;
      }
      return a.identity.key < b.identity.key;
    });

    std::vector<Workspace> out;
    out.reserve(items.size());
    for (Sortable& item : items) {
      out.push_back(std::move(item.workspace));
    }
    return out;
  }

  std::string Model::selector_for(const std::string& key) const {
    for (const Listed& entry : listed_) {
      if (entry.identity.key == key) {
        return entry.identity.selector;
      }
    }
    for (const Rule& rule : rules_) {
      if (rule.identity.key == key) {
        return rule.identity.selector;
      }
    }
    return {};
  }

} // namespace shelly::compositor::hyprland
