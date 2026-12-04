#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// The config schema (CFG-02): the single place a setting is declared.
//
// Validation, the Settings search index, "reset to default" and docs/CONFIG.md are
// all derived from the table built in schema.cpp. Nothing else may know a key's
// type, default or range.
namespace shelly::config {

  using StringList = std::vector<std::string>;

  // std::monostate means "not set" and only occurs for settings declared optional.
  using Value = std::variant<std::monostate, bool, std::int64_t, double, std::string, StringList>;

  // The value as a TOML literal: true, 34, 1.0, "top", ["a", "b"]. Empty for "not set".
  [[nodiscard]] std::string to_toml_literal(const Value& value);

  enum class Type {
    Bool,
    Int,
    Float,
    String,
    Enum,      // A string restricted to `choices`.
    Color,     // "#RRGGBB" or "#RGB".
    ColorSpec, // A palette role from `choices` ("outline_variant"), or a colour as for Color.
    Time,      // "HH:MM", 24-hour.
    TimeZone,  // An IANA zone name such as "Europe/Berlin"; empty for the system's zone.
    List,      // Strings, restricted to `choices` when that is not empty; no duplicates.
  };

  [[nodiscard]] std::string_view type_name(Type type);

  // The ten Settings pages, in sidebar order (SET-03).
  enum class Page { Appearance, Bar, Wallpaper, Launcher, LockScreen, Notifications, Osd, Sounds, Power, NightLight };

  inline constexpr std::array<Page, 10> kPages = {
      Page::Appearance,    Page::Bar, Page::Wallpaper, Page::Launcher, Page::LockScreen,
      Page::Notifications, Page::Osd, Page::Sounds,    Page::Power,    Page::NightLight,
  };

  [[nodiscard]] std::string_view page_title(Page page);

  // The control a setting's row shows in Settings (§5, §6).
  enum class Control {
    Switch,
    Stepper,
    Slider,
    Segmented,
    Dropdown,
    ColorDropdown, // Dropdown with a swatch per choice (WS-15).
    FontDropdown,  // Searchable list of installed font families (APP-01).
    TextField,
    TimeField,
    ColorButton, // Colour button with a hex field (BAR-04).
    Chips,       // A List: one toggle chip per choice, any number on (the wallpaper's effect pool, WALL-02).
    FolderField, // A path: a text field with a button that chooses a folder (WALL-02).
    FileField,   // A path: a text field with a button that chooses an image file (LOCK-07).
    SoundField,  // A sound: a text field with buttons that play it and choose a WAV file (SND-10).
    Custom,      // Edited by a bespoke editor (widget editor, action list, pickers), not a generated row.
  };

  [[nodiscard]] std::string_view control_name(Control control);

  struct Choice {
    std::string value;
    std::string label;
    std::string group; // Optional heading inside a dropdown.
  };

  struct IntChoice {
    std::int64_t value = 0;
    std::string label;
  };

  // A dependency on another setting (SET-11): holds when that setting's value, written
  // as a TOML literal without quotes, is one of `values`.
  struct Condition {
    std::string key;
    std::vector<std::string> values;
    std::string reason; // Tooltip for a row that is disabled because the condition fails.
    // For enabled_when only: the value the row shows while the condition fails, written
    // like `values`. Empty shows the stored value. WS-13: Minimal style forces labels on.
    std::string forced;
  };

  // The milestone whose features are built (requirements §10). Settings shows a setting
  // only once its feature exists, and the widget editor marks widgets that are not there
  // yet. Since M9 everything is built; the switch stays, harmless, as the record of which
  // milestone built what (D235).
  inline constexpr int kBuiltMilestone = 9;

  struct Setting {
    std::string key; // Dotted path in config.toml, for example "bar.thickness".
    Type type = Type::Bool;
    Value fallback;        // The default. "default" is a keyword.
    bool optional = false; // May be absent from the file; the fallback is then "not set".

    // Constraints.
    std::optional<double> minimum;
    std::optional<double> maximum;
    std::vector<std::int64_t> also_allowed; // Int: valid values outside the range (0 = "leave as it is").
    std::vector<IntChoice> int_choices;     // Int: when not empty, the only valid values.
    std::vector<Choice> choices;            // Enum: the valid values. List: the valid items. Bool: labels.

    // Presentation: Settings rows, search (SET-21) and docs/CONFIG.md.
    std::string label;
    std::string description;
    std::vector<std::string> keywords;
    Page page = Page::Appearance;
    std::string subpage; // Widget sub-page under Bar > Widgets (SET-34); empty for a top-level page.
    std::string group;   // Card title on the page (SET-04).
    Control control = Control::Custom;
    std::string unit;                      // "px", "pt", "%".
    std::int64_t step = 1;                 // Int with a Stepper: how far one press moves.
    bool as_duration = false;              // Int in seconds with a Stepper, shown as "30 min", "1 h 30 min".
    double slider_step = 0.0;              // Slider: one step; 0 is one displayed unit, or 1 % of the range.
    double display_scale = 1.0;            // Stored value times this is what the row shows (0.0-1.0 shown as 0-100 %).
    std::optional<Condition> visible_when; // "Shown only when" (SET-11).
    std::optional<Condition> enabled_when; // Disabled with `reason` as a tooltip otherwise (SET-11).
    std::string requirement;               // Requirement ID, for example "BAR-01".
    int milestone = 0;                     // Milestone that builds the feature (§10).

    // "Bar > Widgets > Workspaces", as search results show it (SET-22).
    [[nodiscard]] std::string location() const;

    // Whether the feature exists yet, so Settings shows the setting (kBuiltMilestone).
    [[nodiscard]] bool is_built() const { return milestone <= kBuiltMilestone; }

    // A field of a family of named tables (see Family): its key holds "<name>".
    [[nodiscard]] bool is_field() const;
  };

  // Tables the user names, such as [notification.filter.<name>] (NOT-02). The family's
  // fields are ordinary settings declared once with "<name>" in their key
  // ("notification.filter.<name>.match"); each table the file holds is a member, and a
  // member's keys put its name in place of "<name>" ("notification.filter.mail.match").
  // A family has no members by default.
  inline constexpr std::string_view kMemberPlaceholder = "<name>";

  struct Family {
    std::string key;                 // "notification.filter"
    std::vector<std::size_t> fields; // Indices into Schema::settings(), in declaration order.
  };

  // A member key resolved against its family.
  struct MemberKey {
    const Family* family = nullptr;
    std::string name;                             // "mail"
    const Setting* setting = nullptr;             // The field's declaration; null for the member itself.
    [[nodiscard]] std::string_view field() const; // "match"; empty for the member itself.
  };

  // Member names are TOML bare keys: letters, digits, '-' and '_' (the reference's rule).
  [[nodiscard]] bool is_member_name(std::string_view name);

  // The outcome of checking a candidate value against a setting.
  struct Checked {
    enum class Outcome {
      Ok,       // The value is valid as given.
      Adjusted, // The value was clamped or cleaned up; `value` is the result.
      Rejected, // The value cannot be used; `value` is the default.
    };

    Outcome outcome = Outcome::Ok;
    Value value;
    std::string message; // What was wrong and what was done, for Adjusted and Rejected.
  };

  // Validates and clamps one value (CFG-03). Pure; used by the reader and the writer.
  [[nodiscard]] Checked check_value(const Setting& setting, Value candidate);

  // Parses a value written as in Condition::values ("true", "6", "minimal") for this
  // setting's type. Nothing when the text does not fit the type.
  [[nodiscard]] std::optional<Value> value_from_literal(const Setting& setting, std::string_view text);

  // Lanes of the bar (BAR-11).
  enum class Lane { Start, Center, End };

  [[nodiscard]] std::string_view lane_key(Lane lane);   // "bar.start", ...
  [[nodiscard]] std::string_view lane_title(Lane lane); // "Start", ...

  struct WidgetInfo {
    std::string_view id;   // As written in config.toml.
    std::string_view name; // As shown in Settings.
    Lane default_lane;
    bool default_visible;
    int milestone; // Milestone that builds the widget (§10).
    // Added after the first fifteen: a config file whose lanes do not list it was written
    // before it existed, so it is placed after the widget before it here without a
    // warning (D291).
    bool added_later = false;

    [[nodiscard]] constexpr bool is_built() const { return milestone <= kBuiltMilestone; }
  };

  // WGT-01: exactly these seventeen, each in one lane. Order and visibility are Appendix B.
  inline constexpr std::array<WidgetInfo, 17> kWidgets = {{
      {"launcher", "Launcher", Lane::Start, true, 4},
      {"workspaces", "Workspaces", Lane::Start, true, 1},
      {"active_window", "Active window", Lane::Start, true, 1},
      {"clock", "Clock", Lane::Center, true, 1},
      {"weather", "Weather", Lane::End, false, 3},
      {"cpu", "CPU", Lane::End, false, 3},
      {"ram", "RAM", Lane::End, false, 3},
      {"gpu", "GPU", Lane::End, false, 9, true},
      {"disk", "Disk", Lane::End, false, 9, true},
      {"wallpaper", "Wallpaper", Lane::End, true, 6},
      {"clipboard", "Clipboard", Lane::End, true, 4},
      {"network", "Network", Lane::End, true, 3},
      {"bluetooth", "Bluetooth", Lane::End, true, 3},
      {"audio", "Audio", Lane::End, true, 3},
      {"battery", "Battery", Lane::End, true, 3},
      {"notifications", "Notifications", Lane::End, true, 5},
      {"session", "Session", Lane::End, true, 4},
  }};

  [[nodiscard]] const WidgetInfo* find_widget(std::string_view id);

  // SES-01, in default order.
  inline constexpr std::array<std::string_view, 5> kSessionActions = {
      "lock", "logout", "suspend", "reboot", "shutdown"
  };

  class Schema {
  public:
    // The schema of this build. Built once, immutable afterwards.
    [[nodiscard]] static const Schema& instance();

    [[nodiscard]] const std::vector<Setting>& settings() const { return settings_; }

    // nullptr when the key is not a setting.
    [[nodiscard]] const Setting* find(std::string_view key) const;
    // Position of the setting in settings(), or nothing.
    [[nodiscard]] std::optional<std::size_t> index_of(std::string_view key) const;
    // True when `path` is a table that contains settings ("bar", "widget", "widget.clock").
    [[nodiscard]] bool is_table(std::string_view path) const;

    [[nodiscard]] const std::vector<Family>& families() const { return families_; }
    [[nodiscard]] const Family* find_family(std::string_view key) const;
    // "notification.filter.mail.match" (a field of a member) or "notification.filter.mail"
    // (the member itself); nothing for any other key, or a name that is not allowed.
    [[nodiscard]] std::optional<MemberKey> find_member(std::string_view key) const;

  private:
    Schema();

    std::vector<Setting> settings_;
    std::vector<Family> families_;
  };

} // namespace shelly::config
