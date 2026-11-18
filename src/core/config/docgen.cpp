#include "core/config/docgen.hpp"

#include "core/config/schema.hpp"

#include <cmath>
#include <format>
#include <string_view>
#include <vector>

namespace shelly::config {

  namespace {

    std::string number_text(double value) {
      if (std::nearbyint(value) == value) {
        return std::format("{}", static_cast<std::int64_t>(value));
      }
      return std::format("{}", value);
    }

    // Table cells cannot hold a raw pipe.
    std::string cell(std::string_view text) {
      std::string out;
      for (const char c : text) {
        if (c == '|') {
          out += "\\|";
        } else {
          out.push_back(c);
        }
      }
      return out;
    }

    std::string code(std::string_view text) { return std::format("`{}`", text); }

    std::string allowed_values(const Setting& setting) {
      std::string out;
      const auto append = [&out](const std::string& item) {
        if (!out.empty()) {
          out += ", ";
        }
        out += item;
      };

      switch (setting.type) {
      case Type::Bool:
        return "`true`, `false`";
      case Type::Int:
        if (!setting.int_choices.empty()) {
          for (const IntChoice& entry : setting.int_choices) {
            append(std::format("`{}` ({})", entry.value, entry.label));
          }
          return out;
        }
        out =
            std::format("{} to {}", number_text(setting.minimum.value_or(0)), number_text(setting.maximum.value_or(0)));
        for (const std::int64_t extra : setting.also_allowed) {
          out += std::format(", or {}", extra);
        }
        return out;
      case Type::Float:
        // Fractions, so 0.0 to 1.0 does not read as the integers 0 and 1.
        return std::format("{:.1f} to {:.1f}", setting.minimum.value_or(0), setting.maximum.value_or(0));
      case Type::String:
        return "Any text";
      case Type::Enum:
        for (const Choice& entry : setting.choices) {
          append(code(std::format("\"{}\"", entry.value)));
        }
        return out;
      case Type::Color:
        return "`\"#RRGGBB\"` or `\"#RGB\"`";
      case Type::ColorSpec:
        for (const Choice& entry : setting.choices) {
          append(code(std::format("\"{}\"", entry.value)));
        }
        return "`\"#RRGGBB\"`, `\"#RGB\"`, or a palette role: " + out;
      case Type::Time:
        return "`\"HH:MM\"`, 24-hour";
      case Type::TimeZone:
        return "A time zone name, or empty";
      case Type::List:
        for (const Choice& entry : setting.choices) {
          append(code(std::format("\"{}\"", entry.value)));
        }
        return "A list of: " + out;
      }
      return out;
    }

    std::string default_text(const Setting& setting) {
      const std::string literal = to_toml_literal(setting.fallback);
      return literal.empty() ? "Not set" : code(literal);
    }

    std::string condition_text(const Setting& setting) {
      std::string out;
      const auto describe = [](const Condition& condition) {
        std::string values;
        for (const std::string& value : condition.values) {
          values += (values.empty() ? "" : " or ") + code(value);
        }
        return std::format("{} is {}", code(condition.key), values);
      };
      if (setting.visible_when) {
        out += std::format(" Shown only when {}.", describe(*setting.visible_when));
      }
      if (setting.enabled_when) {
        out += std::format(" Editable only when {}.", describe(*setting.enabled_when));
      }
      return out;
    }

    // "bar" for "bar.thickness", "widget.clock" for "widget.clock.visible".
    std::string_view table_of(std::string_view key) {
      const std::size_t dot = key.rfind('.');
      return dot == std::string_view::npos ? std::string_view{} : key.substr(0, dot);
    }

    std::string_view leaf_of(std::string_view key) {
      const std::size_t dot = key.rfind('.');
      return dot == std::string_view::npos ? key : key.substr(dot + 1);
    }

  } // namespace

  std::string generate_default_config() {
    const std::vector<Setting>& settings = Schema::instance().settings();

    // Tables in the order their first key appears in the schema.
    std::vector<std::string_view> tables;
    for (const Setting& setting : settings) {
      const std::string_view table = table_of(setting.key);
      bool known = false;
      for (const std::string_view seen : tables) {
        known = known || seen == table;
      }
      if (!known) {
        tables.push_back(table);
      }
    }

    std::string out;
    for (const std::string_view table : tables) {
      if (!out.empty()) {
        out += "\n";
      }
      // A family of named tables has no members by default: shown as a commented example.
      const bool family = table.find(kMemberPlaceholder) != std::string_view::npos;
      const std::string_view prefix = family ? "# " : "";
      out += std::format("{}[{}]\n", prefix, table);
      for (const Setting& setting : settings) {
        if (table_of(setting.key) != table) {
          continue;
        }
        out += prefix;
        const std::string literal = to_toml_literal(setting.fallback);
        if (literal.empty()) {
          out += std::format("# {} is not set by default\n", leaf_of(setting.key));
        } else {
          out += std::format("{} = {}\n", leaf_of(setting.key), literal);
        }
      }
    }
    return out;
  }

  std::string generate_reference() {
    const std::vector<Setting>& settings = Schema::instance().settings();

    std::string out =
        "# Shelly configuration reference\n"
        "\n"
        "<!-- Generated from the config schema (src/core/config/schema.cpp) by `meson compile -C build config-doc`.\n"
        "     Do not edit by hand: `meson test` fails when this file and the schema disagree. -->\n"
        "\n"
        "Shelly reads one file, `$XDG_CONFIG_HOME/shelly/config.toml` (usually `~/.config/shelly/config.toml`).\n"
        "\n"
        "- A missing file, or a missing key, means the default.\n"
        "- A value out of range is clamped. A value of the wrong type, or one that is not in the list of allowed\n"
        "  values, is replaced by the default. Either way Shelly logs it and keeps running.\n"
        "- A file with a syntax error is ignored as a whole and the last good configuration stays in effect.\n"
        "- Changes are picked up while Shelly runs; nothing needs a restart.\n"
        "- The Settings app writes this file too. It keeps keys it does not know, but not comments or formatting.\n"
        "- `shelly --check-config` validates the file and prints every problem with its line number.\n"
        "\n"
        "This reference lists the settings that exist so far. Settings of features that follow the reference\n"
        "implementation are added as those features land.\n"
        "\n"
        "Keys holding `<name>` belong to tables you name yourself, any number of them: `<name>` stands for\n"
        "the table's name, made of letters, digits, `-` and `_` (for example `[notification.filter.mail]`).\n";

    for (const Page page : kPages) {
      // Sub-pages in the order they first appear; "" is the page itself and comes first.
      std::vector<std::string_view> subpages;
      for (const Setting& setting : settings) {
        if (setting.page != page) {
          continue;
        }
        bool known = false;
        for (const std::string_view seen : subpages) {
          known = known || seen == setting.subpage;
        }
        if (!known) {
          if (setting.subpage.empty()) {
            subpages.insert(subpages.begin(), setting.subpage);
          } else {
            subpages.push_back(setting.subpage);
          }
        }
      }
      if (subpages.empty()) {
        continue; // No settings on this page yet.
      }

      out += std::format("\n## {}\n", page_title(page));
      for (const std::string_view subpage : subpages) {
        if (!subpage.empty()) {
          out += std::format("\n### {} › Widgets › {}\n", page_title(page), subpage);
        }
        out += "\n| Key | Setting | Type | Default | Allowed values | Description | ID |\n";
        out += "|---|---|---|---|---|---|---|\n";
        for (const Setting& setting : settings) {
          if (setting.page != page || setting.subpage != subpage) {
            continue;
          }
          out += std::format(
              "| {} | {} › {} | {} | {} | {} | {}{} | `{}` |\n", code(setting.key), cell(setting.group),
              cell(setting.label), type_name(setting.type), default_text(setting), cell(allowed_values(setting)),
              cell(setting.description), cell(condition_text(setting)), setting.requirement
          );
        }
      }
    }

    out += "\n## Defaults\n"
           "\n"
           "A `config.toml` that sets every setting to its default. Shelly behaves the same with an empty file.\n"
           "\n"
           "```toml\n";
    out += generate_default_config();
    out += "```\n";
    return out;
  }

} // namespace shelly::config
