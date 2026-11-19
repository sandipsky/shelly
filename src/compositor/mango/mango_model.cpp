#include "compositor/mango/mango_model.hpp"

#include <algorithm>
#include <format>
#include <nlohmann/json.hpp>

namespace shelly::compositor::mango {

  namespace {

    using json = nlohmann::json;

    std::string string_field(const json& object, const char* key) {
      const auto found = object.find(key);
      return found != object.end() && found->is_string() ? found->get<std::string>() : std::string{};
    }

    // An id written as a string, or as a number turned into decimal text.
    std::string id_field(const json& object, const char* key) {
      const auto found = object.find(key);
      if (found == object.end()) {
        return {};
      }
      if (found->is_string()) {
        return found->get<std::string>();
      }
      if (found->is_number_unsigned()) {
        return std::format("{}", found->get<std::uint64_t>());
      }
      if (found->is_number_integer()) {
        return std::format("{}", found->get<long long>());
      }
      return {};
    }

    long long int_field(const json& object, const char* key) {
      const auto found = object.find(key);
      return found != object.end() && found->is_number_integer() ? found->get<long long>() : 0;
    }

    bool bool_field(const json& object, const char* key) {
      const auto found = object.find(key);
      return found != object.end() && found->is_boolean() && found->get<bool>();
    }

    // Positive tag numbers.
    std::vector<int> tag_list(const json& object, const char* key) {
      std::vector<int> tags;
      const auto found = object.find(key);
      if (found == object.end() || !found->is_array()) {
        return tags;
      }
      for (const json& value : *found) {
        if (value.is_number_integer() && value.get<long long>() > 0 && value.get<long long>() < 1000) {
          tags.push_back(static_cast<int>(value.get<long long>()));
        }
      }
      return tags;
    }

    std::string single_line(const std::string& text) {
      std::string out;
      bool space = false;
      for (const char c : text) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
          space = !out.empty();
          continue;
        }
        if (space) {
          out.push_back(' ');
          space = false;
        }
        out.push_back(c);
      }
      return out;
    }

  } // namespace

  std::string view_tag_request(int tag, const std::string& monitor) {
    return monitor.empty() ? std::format("dispatch view,{}\n", tag)
                           : std::format("dispatch viewcrossmon,{},{}\n", tag, monitor);
  }

  std::string monitor_power_request(bool on, const std::string& connector) {
    return std::format("dispatch {},{}\n", on ? "wakeup_monitor" : "sleep_monitor", connector);
  }

  bool reply_is_success(const std::string& reply) {
    const json parsed = json::parse(reply, nullptr, false);
    return parsed.is_object() && bool_field(parsed, "success");
  }

  bool Model::apply_monitors(std::string_view line) {
    const json message = json::parse(line, nullptr, false);
    if (!message.is_object()) {
      return false;
    }
    const auto list = message.find("monitors");
    if (list == message.end() || !list->is_array()) {
      return false; // Not a monitor table: an acknowledgement, or something newer.
    }

    std::vector<Monitor> monitors;
    for (const json& object : *list) {
      if (!object.is_object()) {
        continue;
      }
      Monitor monitor;
      monitor.name = string_field(object, "name");
      if (monitor.name.empty()) {
        continue;
      }
      monitor.selected = bool_field(object, "active");
      if (const auto client = object.find("active_client"); client != object.end() && client->is_object()) {
        monitor.client_id = id_field(*client, "id");
        monitor.client_title = single_line(string_field(*client, "title"));
        monitor.client_app_id = string_field(*client, "appid"); // Mango spells it so.
      }
      if (const auto tags = object.find("tags"); tags != object.end() && tags->is_array()) {
        for (const json& entry : *tags) {
          if (!entry.is_object()) {
            continue;
          }
          Tag tag;
          tag.index = static_cast<int>(int_field(entry, "index"));
          tag.active = bool_field(entry, "is_active");
          tag.urgent = bool_field(entry, "is_urgent");
          tag.occupied = int_field(entry, "client_count") > 0;
          if (tag.index > 0) {
            monitor.tags.push_back(tag);
          }
        }
      }
      // `active_tags`, when it says anything, is what is in view.
      const std::vector<int> active = tag_list(object, "active_tags");
      if (!active.empty()) {
        for (Tag& tag : monitor.tags) {
          tag.active = std::ranges::find(active, tag.index) != active.end();
        }
      }
      monitors.push_back(std::move(monitor));
    }
    monitors_ = std::move(monitors);
    return true;
  }

  bool Model::apply_clients(std::string_view reply) {
    const json message = json::parse(reply, nullptr, false);
    if (!message.is_object()) {
      return false;
    }
    const auto list = message.find("clients");
    if (list == message.end() || !list->is_array()) {
      return false;
    }
    std::vector<Client> clients;
    for (const json& object : *list) {
      if (!object.is_object()) {
        continue;
      }
      Client client;
      client.id = id_field(object, "id");
      client.monitor = string_field(object, "monitor");
      client.tags = tag_list(object, "tags");
      client.focused = bool_field(object, "is_focused");
      clients.push_back(std::move(client));
    }
    clients_ = std::move(clients);
    return true;
  }

  // Mango's overview shows every tag at once. Drawn as it is, every indicator would look
  // focused; as in the reference, only the focused client's tags count as in view then.
  std::vector<Model::Tag> Model::visible_tags(const Monitor& monitor) const {
    std::vector<Tag> tags = monitor.tags;
    const bool all_active =
        !tags.empty() && std::ranges::all_of(tags, [](const Tag& tag) { return tag.active; }) && tags.size() > 1;
    if (!all_active) {
      return tags;
    }
    const Client* focused = nullptr;
    for (const Client& client : clients_) {
      if (client.monitor != monitor.name) {
        continue;
      }
      if (!monitor.client_id.empty() && client.id == monitor.client_id) {
        focused = &client;
        break;
      }
      if (focused == nullptr && client.focused) {
        focused = &client;
      }
    }
    for (std::size_t i = 0; i < tags.size(); ++i) {
      tags[i].active =
          focused != nullptr ? std::ranges::find(focused->tags, tags[i].index) != focused->tags.end() : i == 0;
    }
    return tags;
  }

  const Model::Monitor* Model::selected_monitor() const {
    for (const Monitor& monitor : monitors_) {
      if (monitor.selected) {
        return &monitor;
      }
    }
    return monitors_.empty() ? nullptr : &monitors_.front();
  }

  std::vector<Workspace> Model::workspaces() const {
    const Monitor* selected = selected_monitor();
    std::vector<Workspace> out;
    for (const Monitor& monitor : monitors_) {
      for (const Tag& tag : visible_tags(monitor)) {
        Workspace workspace;
        // Every monitor has its own tag 1: the monitor is part of the id.
        workspace.id = std::format("{}:{}", monitor.name, tag.index);
        workspace.number = tag.index;
        workspace.output = monitor.name;
        workspace.active = tag.active;
        workspace.focused = tag.active && &monitor == selected;
        workspace.urgent = tag.urgent;
        workspace.occupied = tag.occupied;
        out.push_back(std::move(workspace));
      }
    }
    return out;
  }

  std::optional<Window> Model::active_window() const {
    const Monitor* monitor = selected_monitor();
    if (monitor == nullptr || (monitor->client_title.empty() && monitor->client_app_id.empty())) {
      return std::nullopt;
    }
    return Window{monitor->client_app_id, monitor->client_title, monitor->name};
  }

} // namespace shelly::compositor::mango
