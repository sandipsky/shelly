#include "compositor/niri/niri_model.hpp"

#include <algorithm>
#include <format>
#include <nlohmann/json.hpp>

namespace shelly::compositor::niri {

  namespace {

    using json = nlohmann::json;

    // An unsigned number, or a signed one that is not negative. Anything else is absent.
    std::optional<std::uint64_t> unsigned_field(const json& object, const char* key) {
      const auto found = object.find(key);
      if (found == object.end()) {
        return std::nullopt;
      }
      if (found->is_number_unsigned()) {
        return found->get<std::uint64_t>();
      }
      if (found->is_number_integer() && found->get<long long>() >= 0) {
        return static_cast<std::uint64_t>(found->get<long long>());
      }
      return std::nullopt;
    }

    // A missing key, null or a non-string is the empty string.
    std::string string_field(const json& object, const char* key) {
      const auto found = object.find(key);
      return found != object.end() && found->is_string() ? found->get<std::string>() : std::string{};
    }

    bool bool_field(const json& object, const char* key) {
      const auto found = object.find(key);
      return found != object.end() && found->is_boolean() && found->get<bool>();
    }

    // One line, single spaces.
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

    // The overview's state: a bool, a word, or an object with is_open.
    std::optional<bool> overview_state(const json& payload) {
      if (payload.is_boolean()) {
        return payload.get<bool>();
      }
      if (payload.is_string()) {
        const std::string word = payload.get<std::string>();
        if (word == "open" || word == "opened" || word == "true") {
          return true;
        }
        if (word == "closed" || word == "false") {
          return false;
        }
        return std::nullopt;
      }
      if (payload.is_object()) {
        for (const char* key : {"is_open", "isOpen", "open"}) {
          if (const auto found = payload.find(key); found != payload.end()) {
            return overview_state(*found);
          }
        }
      }
      return std::nullopt;
    }

    // The id of an event payload: a bare number, or an object with `id` or `window_id`.
    std::optional<std::uint64_t> payload_id(const json& payload) {
      if (payload.is_number_unsigned()) {
        return payload.get<std::uint64_t>();
      }
      if (payload.is_number_integer() && payload.get<long long>() >= 0) {
        return static_cast<std::uint64_t>(payload.get<long long>());
      }
      if (payload.is_object()) {
        if (std::optional<std::uint64_t> id = unsigned_field(payload, "id")) {
          return id;
        }
        return unsigned_field(payload, "window_id");
      }
      return std::nullopt;
    }

  } // namespace

  std::string focus_workspace_request(std::uint64_t id) {
    return std::format("{{\"Action\":{{\"FocusWorkspace\":{{\"reference\":{{\"Id\":{}}}}}}}}}\n", id);
  }

  std::string maximize_column_request() { return "{\"Action\":{\"MaximizeColumn\":{}}}\n"; }

  // `id` null means the focused window; niri wants the key written out.
  std::string close_window_request() { return "{\"Action\":{\"CloseWindow\":{\"id\":null}}}\n"; }

  std::string quit_request() { return "{\"Action\":{\"Quit\":{\"skip_confirmation\":true}}}\n"; }

  std::string power_monitors_request(bool on) {
    return on ? "{\"Action\":{\"PowerOnMonitors\":{}}}\n" : "{\"Action\":{\"PowerOffMonitors\":{}}}\n";
  }

  bool reply_is_ok(const std::string& reply) {
    const json parsed = json::parse(reply, nullptr, false);
    return parsed.is_object() && parsed.contains("Ok");
  }

  Model::Result Model::apply(std::string_view line) {
    const json message = json::parse(line, nullptr, false);
    if (!message.is_object() || message.size() != 1) {
      return Result::Unchanged;
    }
    const auto item = message.begin();
    const std::string name = item.key();
    const json& payload = item.value();

    if (name == "Ok") {
      return Result::Unchanged; // The handshake.
    }
    if (name == "Err") {
      return Result::Error;
    }

    if (name == "WorkspacesChanged") {
      const json* list = &payload;
      if (payload.is_object()) {
        const auto found = payload.find("workspaces");
        if (found == payload.end()) {
          return Result::Unchanged;
        }
        list = &*found;
      }
      if (!list->is_array()) {
        return Result::Unchanged;
      }
      std::map<std::uint64_t, WorkspaceState> next;
      for (const json& object : *list) {
        if (!object.is_object()) {
          continue;
        }
        const std::optional<std::uint64_t> id = unsigned_field(object, "id");
        const std::optional<std::uint64_t> idx = unsigned_field(object, "idx");
        if (!id || !idx) {
          continue;
        }
        WorkspaceState state;
        state.id = *id;
        state.idx = static_cast<int>(std::min<std::uint64_t>(*idx, 255));
        state.name = string_field(object, "name");
        state.output = string_field(object, "output");
        state.active = bool_field(object, "is_active");
        state.focused = bool_field(object, "is_focused");
        state.urgent = bool_field(object, "is_urgent");
        next.emplace(*id, std::move(state));
      }
      workspaces_ = std::move(next);
      has_workspaces_ = true;
      return Result::Changed;
    }

    if (name == "WorkspaceActivated") {
      const std::optional<std::uint64_t> id = payload.is_object() ? unsigned_field(payload, "id") : std::nullopt;
      const auto found = id ? workspaces_.find(*id) : workspaces_.end();
      if (found == workspaces_.end()) {
        return Result::Unchanged;
      }
      // Shown on its output: the others there are not any more.
      for (auto& [other_id, state] : workspaces_) {
        if (state.output == found->second.output) {
          state.active = other_id == *id;
        }
      }
      if (bool_field(payload, "focused")) {
        for (auto& [other_id, state] : workspaces_) {
          state.focused = other_id == *id;
        }
      }
      return Result::Changed;
    }

    if (name == "WorkspaceUrgencyChanged") {
      const std::optional<std::uint64_t> id = payload.is_object() ? unsigned_field(payload, "id") : std::nullopt;
      const auto found = id ? workspaces_.find(*id) : workspaces_.end();
      if (found == workspaces_.end()) {
        return Result::Unchanged;
      }
      found->second.urgent = bool_field(payload, "urgent");
      return Result::Changed;
    }

    if (name == "WindowsChanged") {
      const json* list = &payload;
      if (payload.is_object()) {
        const auto found = payload.find("windows");
        if (found == payload.end()) {
          return Result::Unchanged;
        }
        list = &*found;
      }
      if (!list->is_array()) {
        return Result::Unchanged;
      }
      std::map<std::uint64_t, WindowState> previous = std::move(windows_);
      windows_.clear();
      focused_window_.reset();
      for (const json& object : *list) {
        const std::optional<std::uint64_t> id = object.is_object() ? unsigned_field(object, "id") : std::nullopt;
        if (!id) {
          continue;
        }
        if (const auto old = previous.find(*id); old != previous.end()) {
          windows_[*id] = old->second; // So a null workspace keeps the last one known.
        }
        merge_window(*id, &object);
        if (!focused_window_ && bool_field(object, "is_focused")) {
          focused_window_ = *id;
        }
      }
      return Result::Changed;
    }

    if (name == "WindowOpenedOrChanged") {
      const json* object = &payload;
      if (payload.is_object() && payload.contains("window")) {
        object = &payload["window"];
      }
      const std::optional<std::uint64_t> id = object->is_object() ? unsigned_field(*object, "id") : std::nullopt;
      if (!id) {
        return Result::Unchanged;
      }
      merge_window(*id, object);
      if (const auto focused = object->find("is_focused"); focused != object->end() && focused->is_boolean()) {
        if (focused->get<bool>()) {
          focused_window_ = *id;
        } else if (focused_window_ == *id) {
          focused_window_.reset();
        }
      }
      return Result::Changed;
    }

    if (name == "WindowClosed") {
      const std::optional<std::uint64_t> id = payload_id(payload);
      if (!id || windows_.erase(*id) == 0) {
        return Result::Unchanged;
      }
      if (focused_window_ == *id) {
        focused_window_.reset();
      }
      return Result::Changed;
    }

    if (name == "WindowFocusChanged") {
      focused_window_ = payload_id(payload); // null: no window has focus.
      return Result::Changed;
    }

    if (name == "OverviewOpenedOrClosed") {
      const std::optional<bool> open = overview_state(payload);
      if (!open || open == overview_open_) {
        return Result::Unchanged;
      }
      overview_open_ = open;
      return Result::Changed;
    }

    return Result::Unchanged;
  }

  void Model::merge_window(std::uint64_t id, const void* data) {
    const json& object = *static_cast<const json*>(data);
    WindowState& state = windows_[id];
    if (object.contains("workspace_id")) {
      // niri sends null while a window is being dragged: keep the workspace it was on,
      // or the workspace would look empty for the length of the drag.
      if (std::optional<std::uint64_t> workspace = unsigned_field(object, "workspace_id")) {
        state.workspace_id = workspace;
      }
    }
    if (object.contains("app_id") || object.contains("class")) {
      state.app_id = string_field(object, "app_id");
      if (state.app_id.empty()) {
        state.app_id = string_field(object, "class");
      }
    }
    if (object.contains("title")) {
      state.title = single_line(string_field(object, "title"));
    }
  }

  std::vector<Workspace> Model::workspaces() const {
    std::vector<const WorkspaceState*> ordered;
    for (const auto& [id, state] : workspaces_) {
      ordered.push_back(&state);
    }
    std::ranges::sort(ordered, [](const WorkspaceState* a, const WorkspaceState* b) {
      if (a->output != b->output) {
        return a->output < b->output;
      }
      if (a->idx != b->idx) {
        return a->idx < b->idx;
      }
      return a->id < b->id;
    });

    std::vector<Workspace> out;
    out.reserve(ordered.size());
    for (const WorkspaceState* state : ordered) {
      Workspace workspace;
      workspace.id = std::format("{}", state->id);
      // niri's index on its output: the reference labels every niri workspace by it.
      workspace.number = state->idx;
      workspace.name = state->name;
      workspace.output = state->output;
      workspace.active = state->active;
      workspace.focused = state->focused;
      workspace.urgent = state->urgent;
      workspace.occupied =
          std::ranges::any_of(windows_, [state](const auto& entry) { return entry.second.workspace_id == state->id; });
      out.push_back(std::move(workspace));
    }
    return out;
  }

  std::optional<Window> Model::active_window() const {
    if (!focused_window_) {
      return std::nullopt;
    }
    const auto found = windows_.find(*focused_window_);
    if (found == windows_.end()) {
      return std::nullopt;
    }
    Window window;
    window.app_id = found->second.app_id;
    window.title = found->second.title;
    if (found->second.workspace_id) {
      if (const auto workspace = workspaces_.find(*found->second.workspace_id); workspace != workspaces_.end()) {
        window.output = workspace->second.output;
      }
    }
    return window;
  }

  std::optional<std::uint64_t> Model::workspace_id(const std::string& id) const {
    for (const auto& [niri_id, state] : workspaces_) {
      if (std::format("{}", niri_id) == id) {
        return niri_id;
      }
    }
    return std::nullopt;
  }

} // namespace shelly::compositor::niri
