#include "core/config/snapshot.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <format>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <toml++/toml.hpp>

namespace shelly::config {

  namespace {

    std::size_t index_or_throw(std::string_view key) {
      const std::optional<std::size_t> index = Schema::instance().index_of(key);
      if (!index) {
        throw std::out_of_range(std::format("'{}' is not a config key", key));
      }
      return *index;
    }

    Position position_of_node(const toml::node& node) {
      const toml::source_position& begin = node.source().begin;
      return Position{static_cast<int>(begin.line), static_cast<int>(begin.column)};
    }

    // The node at a dotted path, or nullptr. A non-table on the way means "not there";
    // the unknown-key walk reports that separately.
    const toml::node* find_node(const toml::table& root, std::string_view key) {
      const toml::table* table = &root;
      while (true) {
        const std::size_t dot = key.find('.');
        if (dot == std::string_view::npos) {
          return table->get(key);
        }
        const toml::node* child = table->get(key.substr(0, dot));
        if (child == nullptr || !child->is_table()) {
          return nullptr;
        }
        table = child->as_table();
        key.remove_prefix(dot + 1);
      }
    }

    // A TOML node as a candidate Value, or nothing when no setting could hold it.
    std::optional<Value> to_value(const toml::node& node) {
      if (const auto* boolean = node.as_boolean()) {
        return Value{boolean->get()};
      }
      if (const auto* integer = node.as_integer()) {
        return Value{static_cast<std::int64_t>(integer->get())};
      }
      if (const auto* number = node.as_floating_point()) {
        return Value{number->get()};
      }
      if (const auto* string = node.as_string()) {
        return Value{string->get()};
      }
      if (const auto* array = node.as_array()) {
        StringList items;
        for (const toml::node& element : *array) {
          const auto* item = element.as_string();
          if (item == nullptr) {
            return std::nullopt;
          }
          items.push_back(item->get());
        }
        return Value{std::move(items)};
      }
      return std::nullopt;
    }

    std::string_view node_kind(const toml::node& node) {
      if (node.is_table()) {
        return "a table";
      }
      if (node.is_array()) {
        return "a list that is not all strings";
      }
      if (node.is_date() || node.is_time() || node.is_date_time()) {
        return "a date or time (put it in quotes)";
      }
      return "an unsupported value";
    }

    // Reports keys the schema does not know. They are ignored, not errors: a file written
    // for a newer Shelly must still load.
    void report_unknown(const toml::table& table, const std::string& prefix, std::vector<Problem>& problems) {
      const Schema& schema = Schema::instance();
      for (auto&& [key, node] : table) {
        const std::string path = prefix.empty() ? std::string{key.str()} : std::format("{}.{}", prefix, key.str());
        if (schema.find(path) != nullptr) {
          continue; // Validated with the settings.
        }

        const Position position = position_of_node(node);
        if (schema.is_table(path)) {
          if (const toml::table* child = node.as_table()) {
            report_unknown(*child, path, problems);
          } else {
            problems.push_back(
                {Problem::Severity::Warning, path, position.line, position.column,
                 std::format("expected a table of settings ([{}]); ignoring it", path)}
            );
          }
          continue;
        }

        problems.push_back(
            {Problem::Severity::Warning, path, position.line, position.column,
             node.is_table() ? "unknown section; ignoring it" : "unknown key; ignoring it"}
        );
      }
    }

    struct Positions {
      std::map<std::string, Position, std::less<>> by_key;
    };

    Position lookup_position(std::string_view key, const void* context) {
      const auto* positions = static_cast<const Positions*>(context);
      const auto found = positions->by_key.find(key);
      return found == positions->by_key.end() ? Position{} : found->second;
    }

    bool contains(const StringList& list, std::string_view item) { return std::ranges::find(list, item) != list.end(); }

  } // namespace

  std::string format_problem(const Problem& problem, const std::filesystem::path& file) {
    std::string out = file.string();
    if (problem.line > 0) {
      out += std::format(":{}:{}", problem.line, problem.column > 0 ? problem.column : 1);
    }
    out += problem.severity == Problem::Severity::Error ? ": error: " : ": warning: ";
    if (!problem.key.empty()) {
      out += problem.key + ": ";
    }
    out += problem.message;
    return out;
  }

  // ---- Snapshot --------------------------------------------------------------------------------

  Snapshot::Snapshot() {
    const std::vector<Setting>& settings = Schema::instance().settings();
    values_.reserve(settings.size());
    for (const Setting& setting : settings) {
      values_.push_back(setting.fallback);
    }
  }

  const Value& Snapshot::get(std::string_view key) const { return values_[index_or_throw(key)]; }

  bool Snapshot::is_set(std::string_view key) const { return !std::holds_alternative<std::monostate>(get(key)); }

  bool Snapshot::get_bool(std::string_view key) const { return std::get<bool>(get(key)); }

  std::int64_t Snapshot::get_int(std::string_view key) const { return std::get<std::int64_t>(get(key)); }

  double Snapshot::get_number(std::string_view key) const {
    const Value& value = get(key);
    if (const auto* integer = std::get_if<std::int64_t>(&value)) {
      return static_cast<double>(*integer);
    }
    return std::get<double>(value);
  }

  const std::string& Snapshot::get_string(std::string_view key) const { return std::get<std::string>(get(key)); }

  const StringList& Snapshot::get_list(std::string_view key) const { return std::get<StringList>(get(key)); }

  void Snapshot::set(std::string_view key, Value value) { values_[index_or_throw(key)] = std::move(value); }

  bool Snapshot::holds(const Condition& condition) const {
    const Value& value = get(condition.key);
    // Compare as the bare text a user would write: top, true, 500.
    std::string text = to_toml_literal(value);
    if (std::holds_alternative<std::string>(value)) {
      text = std::get<std::string>(value);
    }
    return std::ranges::find(condition.values, text) != condition.values.end();
  }

  std::vector<std::string> Snapshot::changed_keys(const Snapshot& other) const {
    const std::vector<Setting>& settings = Schema::instance().settings();
    std::vector<std::string> keys;
    for (std::size_t i = 0; i < settings.size(); ++i) {
      if (values_[i] != other.values_[i]) {
        keys.push_back(settings[i].key);
      }
    }
    return keys;
  }

  // ---- Cross-key rules -------------------------------------------------------------------------

  void normalize(
      Snapshot& snapshot, std::vector<Problem>* problems,
      Position (*position_of)(std::string_view key, const void* context), const void* context
  ) {
    const auto report = [&](std::string_view key, std::string message) {
      if (problems == nullptr) {
        return;
      }
      const Position position = position_of != nullptr ? position_of(key, context) : Position{};
      problems->push_back(
          {Problem::Severity::Warning, std::string{key}, position.line, position.column, std::move(message)}
      );
    };

    // WGT-01: each widget exists once and sits in exactly one lane.
    constexpr std::array<Lane, 3> kLanes = {Lane::Start, Lane::Center, Lane::End};
    std::array<StringList, 3> lanes;
    std::map<std::string, std::string_view, std::less<>> placed; // widget id -> lane key
    for (std::size_t i = 0; i < kLanes.size(); ++i) {
      const std::string_view key = lane_key(kLanes[i]);
      for (const std::string& id : snapshot.get_list(key)) {
        const auto [entry, inserted] = placed.emplace(id, key);
        if (!inserted) {
          report(key, std::format("\"{}\" is already in {}; ignoring it here", id, entry->second));
          continue;
        }
        lanes[i].push_back(id);
      }
    }
    for (const WidgetInfo& widget : kWidgets) {
      if (placed.contains(widget.id)) {
        continue;
      }
      const std::size_t lane = static_cast<std::size_t>(widget.default_lane);
      const std::string_view key = lane_key(widget.default_lane);
      lanes[lane].emplace_back(widget.id);
      report(key, std::format("\"{}\" is not in any lane; adding it to {}", widget.id, key));
    }
    for (std::size_t i = 0; i < kLanes.size(); ++i) {
      snapshot.set(lane_key(kLanes[i]), std::move(lanes[i]));
    }

    // SES-01: the order lists all five actions; hidden ones are a subset.
    constexpr std::string_view kActions = "widget.session.actions";
    StringList actions = snapshot.get_list(kActions);
    for (const std::string_view action : kSessionActions) {
      if (!contains(actions, action)) {
        actions.emplace_back(action);
        report(kActions, std::format("\"{}\" is missing; adding it at the end", action));
      }
    }
    snapshot.set(kActions, std::move(actions));
  }

  // ---- Loading ---------------------------------------------------------------------------------

  LoadResult load_text(std::string_view text) {
    LoadResult result;

    toml::table root;
    try {
      root = toml::parse(text);
    } catch (const toml::parse_error& error) {
      const toml::source_position& begin = error.source().begin;
      result.parsed = false;
      result.problems.push_back(
          {Problem::Severity::Error, "", static_cast<int>(begin.line), static_cast<int>(begin.column),
           std::format("syntax error: {}", error.description())}
      );
      return result;
    }

    Positions positions;
    for (const Setting& setting : Schema::instance().settings()) {
      const toml::node* node = find_node(root, setting.key);
      if (node == nullptr) {
        continue; // Absent: the default stays.
      }
      const Position position = position_of_node(*node);
      positions.by_key.emplace(setting.key, position);

      std::optional<Value> candidate = to_value(*node);
      if (!candidate) {
        const std::string fallback = to_toml_literal(setting.fallback);
        result.problems.push_back(
            {Problem::Severity::Warning, setting.key, position.line, position.column,
             std::format(
                 "got {}; {}", node_kind(*node),
                 fallback.empty() ? "leaving it unset" : std::format("using the default {}", fallback)
             )}
        );
        continue;
      }

      Checked checked = check_value(setting, std::move(*candidate));
      if (checked.outcome != Checked::Outcome::Ok) {
        result.problems.push_back(
            {Problem::Severity::Warning, setting.key, position.line, position.column, std::move(checked.message)}
        );
      }
      result.snapshot.set(setting.key, std::move(checked.value));
    }

    report_unknown(root, "", result.problems);
    normalize(result.snapshot, &result.problems, &lookup_position, &positions);

    std::ranges::stable_sort(result.problems, [](const Problem& a, const Problem& b) {
      return a.line != b.line ? a.line < b.line : a.column < b.column;
    });
    return result;
  }

  LoadResult load_file(const std::filesystem::path& file) {
    std::ifstream stream{file, std::ios::binary};
    if (!stream) {
      const int error = errno;
      LoadResult result;
      std::error_code ignored;
      if (!std::filesystem::exists(file, ignored)) {
        result.file_missing = true; // Defaults (CFG-03).
        return result;
      }
      result.parsed = false;
      result.problems.push_back(
          {Problem::Severity::Error, "", 0, 0, std::format("cannot read the file: {}", std::strerror(error))}
      );
      return result;
    }

    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return load_text(buffer.str());
  }

} // namespace shelly::config
