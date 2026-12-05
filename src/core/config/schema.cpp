#include "core/config/schema.hpp"

#include "core/color.hpp"
#include "core/night_light.hpp"
#include "core/wallpaper.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <glib.h>
#include <utility>

namespace shelly::config {

  namespace {

    // ---- Builders ---------------------------------------------------------------------------

    Setting base(std::string key, Type type, Value fallback, std::string requirement) {
      Setting setting;
      setting.key = std::move(key);
      setting.type = type;
      setting.fallback = std::move(fallback);
      setting.requirement = std::move(requirement);
      return setting;
    }

    Setting boolean(std::string key, bool fallback, std::string requirement) {
      Setting setting = base(std::move(key), Type::Bool, fallback, std::move(requirement));
      setting.control = Control::Switch;
      return setting;
    }

    Setting integer(
        std::string key, std::int64_t fallback, std::int64_t minimum, std::int64_t maximum, std::string requirement
    ) {
      Setting setting = base(std::move(key), Type::Int, fallback, std::move(requirement));
      setting.minimum = static_cast<double>(minimum);
      setting.maximum = static_cast<double>(maximum);
      setting.control = Control::Stepper;
      return setting;
    }

    Setting
    integer_choice(std::string key, std::int64_t fallback, std::vector<IntChoice> choices, std::string requirement) {
      Setting setting = base(std::move(key), Type::Int, fallback, std::move(requirement));
      setting.int_choices = std::move(choices);
      setting.control = Control::Dropdown;
      return setting;
    }

    Setting number(std::string key, double fallback, double minimum, double maximum, std::string requirement) {
      Setting setting = base(std::move(key), Type::Float, fallback, std::move(requirement));
      setting.minimum = minimum;
      setting.maximum = maximum;
      setting.control = Control::Slider;
      return setting;
    }

    // A number that may be absent from the file.
    Setting optional_number(std::string key, double minimum, double maximum, std::string requirement) {
      Setting setting = base(std::move(key), Type::Float, std::monostate{}, std::move(requirement));
      setting.optional = true;
      setting.minimum = minimum;
      setting.maximum = maximum;
      setting.control = Control::Custom;
      return setting;
    }

    Setting text(std::string key, std::string fallback, std::string requirement) {
      Setting setting = base(std::move(key), Type::String, std::move(fallback), std::move(requirement));
      setting.control = Control::TextField;
      return setting;
    }

    Setting choice(std::string key, std::string fallback, std::vector<Choice> choices, std::string requirement) {
      Setting setting = base(std::move(key), Type::Enum, std::move(fallback), std::move(requirement));
      // Short lists read best as a segmented control; longer ones as a dropdown (DESIGN.md).
      setting.control = choices.size() <= 4 ? Control::Segmented : Control::Dropdown;
      setting.choices = std::move(choices);
      return setting;
    }

    Setting color(std::string key, std::string fallback, std::string requirement) {
      Setting setting = base(std::move(key), Type::Color, std::move(fallback), std::move(requirement));
      setting.control = Control::ColorButton;
      return setting;
    }

    // NOT-02, OSD-01: the reference's colour specs, "a palette role or a hex colour".
    std::vector<Choice> palette_role_choices() {
      constexpr const char* kPalette = "Palette";
      return {
          {"outline_variant", "Outline variant", kPalette},
          {"surface", "Surface", kPalette},
          {"surface_container_low", "Surface container low", kPalette},
          {"surface_container", "Surface container", kPalette},
          {"surface_container_high", "Surface container high", kPalette},
          {"on_surface", "On surface", kPalette},
          {"on_surface_variant", "On surface variant", kPalette},
          {"primary", "Primary", kPalette},
          {"on_primary", "On primary", kPalette},
          {"secondary", "Secondary", kPalette},
          {"on_secondary", "On secondary", kPalette},
          {"tertiary", "Tertiary", kPalette},
          {"on_tertiary", "On tertiary", kPalette},
          {"error", "Error", kPalette},
          {"on_error", "On error", kPalette},
          {"hover", "Hover", kPalette},
          {"on_hover", "On hover", kPalette},
      };
    }

    Setting color_spec(std::string key, std::string fallback, std::string requirement) {
      Setting setting = base(std::move(key), Type::ColorSpec, std::move(fallback), std::move(requirement));
      setting.choices = palette_role_choices();
      setting.control = Control::ColorButton;
      return setting;
    }

    // An integer that may be absent from the file.
    Setting optional_integer(std::string key, std::int64_t minimum, std::int64_t maximum, std::string requirement) {
      Setting setting = base(std::move(key), Type::Int, std::monostate{}, std::move(requirement));
      setting.optional = true;
      setting.minimum = static_cast<double>(minimum);
      setting.maximum = static_cast<double>(maximum);
      setting.control = Control::Custom;
      return setting;
    }

    Setting time_of_day(std::string key, std::string fallback, std::string requirement) {
      Setting setting = base(std::move(key), Type::Time, std::move(fallback), std::move(requirement));
      setting.control = Control::TimeField;
      return setting;
    }

    Setting list(std::string key, StringList fallback, std::vector<Choice> allowed, std::string requirement) {
      Setting setting = base(std::move(key), Type::List, std::move(fallback), std::move(requirement));
      setting.choices = std::move(allowed);
      setting.control = Control::Custom;
      return setting;
    }

    // Fills in the presentation fields; returns the setting so calls chain.
    Setting describe(
        Setting setting, Page page, std::string subpage, std::string group, std::string label, std::string description,
        std::vector<std::string> keywords = {}
    ) {
      setting.page = page;
      setting.subpage = std::move(subpage);
      setting.group = std::move(group);
      setting.label = std::move(label);
      setting.description = std::move(description);
      setting.keywords = std::move(keywords);
      return setting;
    }

    Condition when(std::string key, std::vector<std::string> values, std::string reason = {}) {
      Condition condition;
      condition.key = std::move(key);
      condition.values = std::move(values);
      condition.reason = std::move(reason);
      return condition;
    }

    // ---- Shared choice lists ----------------------------------------------------------------

    std::vector<Choice> display_choices() { return {{"icon", "Icon", ""}, {"text", "Text", ""}, {"both", "Both", ""}}; }

    std::vector<IntChoice> weight_choices() {
      return {{400, "Regular"}, {500, "Medium"}, {600, "Semibold"}, {700, "Bold"}};
    }

    // PWR-01 to PWR-04. Stored in seconds; 0 is "Never" (PWR-15).
    std::vector<IntChoice> timeout_choices() {
      return {
          {0, "Never"},         {60, "1 minute"},     {120, "2 minutes"},  {180, "3 minutes"},
          {300, "5 minutes"},   {600, "10 minutes"},  {900, "15 minutes"}, {1200, "20 minutes"},
          {1800, "30 minutes"}, {2700, "45 minutes"}, {3600, "1 hour"},    {7200, "2 hours"},
      };
    }

    // WS-15: only colours that make sense for an indicator. The first group is the shell's own
    // palette roles (named as in the reference so its colour settings map directly, DS-11); the
    // second is the GNOME accents of Appendix C.
    std::vector<Choice> workspace_color_choices() {
      constexpr const char* kPalette = "Palette";
      constexpr const char* kGnome = "GNOME";
      return {
          {"primary", "Primary", kPalette},
          {"secondary", "Secondary", kPalette},
          {"tertiary", "Tertiary", kPalette},
          {"error", "Error", kPalette},
          {"on_surface", "On surface", kPalette},
          {"on_surface_variant", "On surface variant", kPalette},
          {"surface_container", "Surface container", kPalette},
          {"outline_variant", "Outline variant", kPalette},
          {"gnome:blue", "Blue", kGnome},
          {"gnome:teal", "Teal", kGnome},
          {"gnome:green", "Green", kGnome},
          {"gnome:yellow", "Yellow", kGnome},
          {"gnome:orange", "Orange", kGnome},
          {"gnome:red", "Red", kGnome},
          {"gnome:pink", "Pink", kGnome},
          {"gnome:purple", "Purple", kGnome},
          {"gnome:slate", "Slate", kGnome},
      };
    }

    std::vector<Choice> widget_choices() {
      std::vector<Choice> choices;
      for (const WidgetInfo& widget : kWidgets) {
        choices.push_back({std::string{widget.id}, std::string{widget.name}, ""});
      }
      return choices;
    }

    StringList default_lane(Lane lane) {
      StringList ids;
      for (const WidgetInfo& widget : kWidgets) {
        if (widget.default_lane == lane) {
          ids.emplace_back(widget.id);
        }
      }
      return ids;
    }

    std::vector<Choice> session_action_choices() {
      return {
          {"lock", "Lock", ""},     {"logout", "Log out", ""},     {"suspend", "Suspend", ""},
          {"reboot", "Reboot", ""}, {"shutdown", "Shut down", ""},
      };
    }

    // ---- The table ---------------------------------------------------------------------------
    //
    // Keys of [NEW] features are fixed by Appendix A of the requirements. Keys of [REF]
    // features are added with each feature's parity file (REF-10), not here in advance.

    void add_appearance(std::vector<Setting>& out) {
      const Page page = Page::Appearance;

      out.push_back(describe(
          text("appearance.font_family", "", "APP-01"), page, "", "Fonts", "Font family",
          "Font for every Shelly surface and for the system UI font. Until one is chosen, the system font stays as "
          "it is.",
          {"typeface", "text", "system font"}
      ));
      out.back().control = Control::FontDropdown;

      Setting size = integer("appearance.system_font_size", 0, 8, 20, "APP-02");
      size.also_allowed = {0};
      size.unit = "pt";
      out.push_back(describe(
          std::move(size), page, "", "Fonts", "Font size",
          "Size of the system UI font; text inside Shelly is not affected. Until one is chosen, the system size "
          "stays as it is.",
          {"text size", "system font", "scale"}
      ));
    }

    void add_bar(std::vector<Setting>& out) {
      const Page page = Page::Bar;

      out.push_back(describe(
          choice(
              "bar.position", "top",
              {{"top", "Top", ""}, {"bottom", "Bottom", ""}, {"left", "Left", ""}, {"right", "Right", ""}}, "BAR-02"
          ),
          page, "", "Layout", "Position", "Screen edge the bar sits on.", {"edge", "side", "vertical", "horizontal"}
      ));

      Setting thickness = integer("bar.thickness", 34, 24, 64, "BAR-01");
      thickness.unit = "px";
      out.push_back(describe(
          std::move(thickness), page, "", "Layout", "Height",
          "Thickness of the bar: its height at the top or bottom, its width at the left or right.",
          {"thickness", "width", "size"}
      ));

      out.push_back(describe(
          choice("bar.autohide", "off", {{"off", "Off", ""}, {"on", "On", ""}, {"smart", "Smart", ""}}, "BAR-07"), page,
          "", "Layout", "Auto-hide",
          "On hides the bar until the pointer reaches its screen edge. Smart shows it only while the workspace is "
          "empty.",
          {"hide", "reveal", "intellihide"}
      ));

      out.push_back(describe(
          color("bar.color", "#0B0B0E", "BAR-04"), page, "", "Style", "Colour",
          "Background colour of the bar. Text and icons switch between light and dark to stay readable.",
          {"color", "background", "tint"}
      ));

      Setting opacity = number("bar.background_opacity", 1.0, 0.0, 1.0, "BAR-03");
      opacity.unit = "%";
      opacity.display_scale = 100.0;
      out.push_back(describe(
          std::move(opacity), page, "", "Style", "Opacity", "Opacity of the bar background. Widgets stay fully opaque.",
          {"transparency", "alpha", "translucent"}
      ));

      Setting font_size = integer("bar.font_size", 13, 9, 20, "BAR-05");
      font_size.unit = "px";
      out.push_back(describe(
          std::move(font_size), page, "", "Style", "Font size", "Size of widget text. Glyphs scale with it.",
          {"text size", "icon size"}
      ));

      out.push_back(describe(
          integer_choice("bar.font_weight", 500, weight_choices(), "BAR-06"), page, "", "Style", "Font boldness",
          "Weight of widget text. Some widgets can override it.", {"weight", "bold", "medium", "semibold"}
      ));

      const char* lane_help = "Widgets in this lane, in order. Each of the seventeen widgets sits in exactly one lane.";
      out.push_back(describe(
          list("bar.start", default_lane(Lane::Start), widget_choices(), "BAR-08"), page, "", "Widgets",
          "Start widgets", lane_help, {"left", "top", "lane", "order", "arrange"}
      ));
      out.push_back(describe(
          list("bar.center", default_lane(Lane::Center), widget_choices(), "BAR-08"), page, "", "Widgets",
          "Center widgets", lane_help, {"middle", "centre", "lane", "order", "arrange"}
      ));
      out.push_back(describe(
          list("bar.end", default_lane(Lane::End), widget_choices(), "BAR-08"), page, "", "Widgets", "End widgets",
          lane_help, {"right", "bottom", "lane", "order", "arrange"}
      ));
    }

    // widget.<id>.visible for all seventeen (WGT-01); the eye toggle of the widget editor (SET-33).
    void add_widget_visibility(std::vector<Setting>& out) {
      for (const WidgetInfo& widget : kWidgets) {
        Setting visible = boolean(std::format("widget.{}.visible", widget.id), widget.default_visible, "WGT-01");
        visible.control = Control::Custom;
        out.push_back(describe(
            std::move(visible), Page::Bar, std::string{widget.name}, "Widget", "Show on bar",
            std::format("Whether the {} widget is shown on the bar.", widget.name), {"hide", "visible", "eye"}
        ));
      }
    }

    void add_widgets(std::vector<Setting>& out) {
      const Page page = Page::Bar;
      const std::vector<std::string> with_text = {"text", "both"};
      const std::vector<std::string> with_icon = {"icon", "both"};

      // Launcher widget
      out.push_back(describe(
          choice("widget.launcher.display", "icon", display_choices(), "LW-01"), page, "Launcher", "Display", "Display",
          "What the launcher button shows.", {"icon", "label"}
      ));
      Setting launcher_icon = text("widget.launcher.icon", "", "LW-02");
      launcher_icon.control = Control::Custom;
      launcher_icon.visible_when = when("widget.launcher.display", with_icon);
      out.push_back(describe(
          std::move(launcher_icon), page, "Launcher", "Display", "Icon",
          "A Tabler glyph name, \"bundled:<name>\" or \"file:/path/to/icon.svg\". Empty uses the default glyph.",
          {"glyph", "svg", "logo"}
      ));
      Setting launcher_text = text("widget.launcher.text", "Apps", "LW-03");
      launcher_text.visible_when = when("widget.launcher.display", with_text);
      out.push_back(describe(
          std::move(launcher_text), page, "Launcher", "Display", "Text", "Label shown on the launcher button.",
          {"label", "caption"}
      ));
      Setting launcher_bold = boolean("widget.launcher.bold", false, "LW-04");
      launcher_bold.visible_when = when("widget.launcher.display", with_text);
      out.push_back(describe(
          std::move(launcher_bold), page, "Launcher", "Display", "Bold text",
          "Use weight 700 instead of the bar's font boldness.", {"weight"}
      ));

      // Wallpaper widget
      out.push_back(describe(
          boolean("widget.wallpaper.open_near_widget", false, "WPW-01"), page, "Wallpaper", "Popup", "Open near widget",
          "Open the wallpaper popup next to the widget instead of centred.", {"placement", "position", "centre"}
      ));

      // Active window
      out.push_back(describe(
          choice("widget.active_window.display", "both", display_choices(), "AW-01"), page, "Active window", "Display",
          "Display", "Show the application icon, the text, or both.", {"title", "icon"}
      ));
      Setting active_window_text = choice(
          "widget.active_window.text", "title",
          {{"title", "Window title", ""}, {"app_name", "Application name", ""}}, "AW-08"
      );
      active_window_text.visible_when = when("widget.active_window.display", with_text);
      out.push_back(describe(
          std::move(active_window_text), page, "Active window", "Display", "Text",
          "Show the window's title, or the application's name from its desktop entry.",
          {"title", "name", "desktop", "application"}
      ));
      out.push_back(describe(
          text("widget.active_window.empty_text", "", "AW-02"), page, "Active window", "Display",
          "Text when no window is active", "Shown when no window has focus. Empty shows nothing.",
          {"placeholder", "desktop", "idle"}
      ));
      out.push_back(describe(
          boolean("widget.active_window.bold", false, "AW-03"), page, "Active window", "Display", "Bold text",
          "Use weight 700 instead of the bar's font boldness.", {"weight"}
      ));

      // Weather
      out.push_back(describe(
          choice(
              "widget.weather.unit", "celsius", {{"celsius", "Celsius", ""}, {"fahrenheit", "Fahrenheit", ""}}, "WX-02"
          ),
          page, "Weather", "Weather", "Temperature unit", "Unit for the temperature on the bar and in the tooltip.",
          {"degrees", "metric", "imperial"}
      ));

      // Workspaces
      out.push_back(describe(
          choice("widget.workspaces.type", "fixed", {{"fixed", "Fixed", ""}, {"dynamic", "Dynamic", ""}}, "WS-01"),
          page, "Workspaces", "General", "Type",
          "Fixed always shows a set number of workspaces. Dynamic shows the ones the compositor reports.",
          {"mode", "static"}
      ));
      Setting workspace_count = integer("widget.workspaces.count", 6, 1, 20, "WS-02");
      workspace_count.visible_when = when("widget.workspaces.type", {"fixed"});
      out.push_back(describe(
          std::move(workspace_count), page, "Workspaces", "General", "Number of workspaces",
          "How many workspaces the widget shows.", {"count", "amount"}
      ));
      out.push_back(describe(
          boolean("widget.workspaces.scroll_wrap", false, "WS-04"), page, "Workspaces", "General", "Scroll wraparound",
          "Scrolling past the last workspace continues at the first, and the other way round.",
          {"wrap", "cycle", "wheel"}
      ));
      out.push_back(describe(
          choice(
              "widget.workspaces.style", "minimal",
              {{"pills", "Pills", ""},
               {"minimal", "Minimal", ""},
               {"circle", "Circle", ""},
               {"rectangular", "Rectangular", ""}},
              "WS-05"
          ),
          page, "Workspaces", "Appearance", "Style", "Shape of the workspace indicators.",
          {"dots", "shape", "indicator"}
      ));
      out.back().control = Control::Dropdown;
      Setting show_labels = boolean("widget.workspaces.show_labels", true, "WS-03");
      show_labels.enabled_when =
          when("widget.workspaces.style", {"pills", "circle", "rectangular"}, "Minimal style always shows labels.");
      show_labels.enabled_when->forced = "true"; // WS-13: forced on while Minimal is selected.
      out.push_back(describe(
          std::move(show_labels), page, "Workspaces", "Appearance", "Show labels",
          "Show the workspace number on each indicator.", {"numbers", "names"}
      ));

      struct WorkspaceColor {
        const char* key;
        const char* fallback;
        const char* label;
        const char* description;
        const char* requirement;
      };
      // WS-08's default is the reference's; confirm it against the checkout in docs/parity/workspaces.md.
      const WorkspaceColor workspace_colors[] = {
          {"widget.workspaces.focused_color", "primary", "Focused colour", "Colour of the focused workspace.", "WS-06"},
          {"widget.workspaces.occupied_color", "secondary", "Occupied colour",
           "Colour of workspaces that have windows.", "WS-07"},
          {"widget.workspaces.empty_color", "secondary", "Empty colour", "Colour of workspaces without windows.",
           "WS-08"},
          {"widget.workspaces.urgent_color", "error", "Urgent colour",
           "Colour of a workspace with a window that wants attention.", "WS-09"},
      };
      for (const WorkspaceColor& entry : workspace_colors) {
        Setting setting = choice(entry.key, entry.fallback, workspace_color_choices(), entry.requirement);
        setting.control = Control::ColorDropdown;
        out.push_back(describe(
            std::move(setting), page, "Workspaces", "Colours", entry.label, entry.description, {"color", "accent"}
        ));
      }

      // CPU, RAM, GPU, Disk: a glyph with an optional value, one of two that a click on the
      // widget switches between (SYS-03). The switch keeps the key it had when the value
      // could only be a percentage (D289).
      struct Monitor {
        const char* id;
        const char* subpage;
        const char* shown; // What the Show value switch says.
        const char* first; // The value a widget starts with, and its label.
        const char* first_label;
        const char* second;
        const char* second_label;
        const char* value; // What the Value row says.
        std::vector<std::string> keywords;
        const char* requirements[2];
      };
      const Monitor monitors[] = {
          {"cpu",
           "CPU",
           "Show the CPU's usage or temperature next to the glyph.",
           "usage",
           "Usage",
           "temperature",
           "Temperature",
           "What the value shows: usage in percent, or the temperature in °C. Clicking the widget "
           "switches it.",
           {"temp", "degrees", "celsius", "heat", "load"},
           {"CPU-01", "CPU-02"}},
          {"ram",
           "RAM",
           "Show the memory in use next to the glyph.",
           "percentage",
           "Percentage",
           "used",
           "Amount",
           "What the value shows: the share of memory in use, or the amount in GiB. Clicking the widget switches it.",
           {"memory", "gib", "gigabytes", "used"},
           {"RAM-01", "RAM-02"}},
          {"gpu",
           "GPU",
           "Show the graphics card's usage or temperature next to the glyph.",
           "usage",
           "Usage",
           "temperature",
           "Temperature",
           "What the value shows: usage in percent, or the temperature in °C. Clicking the widget switches it.",
           {"temp", "degrees", "celsius", "heat", "load", "graphics"},
           {"GPU-01", "GPU-02"}},
          {"disk",
           "Disk",
           "Show how full the root partition is next to the glyph.",
           "percentage",
           "Percentage",
           "used",
           "Amount",
           "What the value shows: the share of the root partition in use, or the amount in GiB. Clicking the "
           "widget switches it.",
           {"storage", "space", "root", "partition", "filesystem", "drive", "ssd", "gib", "gigabytes", "used"},
           {"DISK-01", "DISK-02"}},
      };
      for (const Monitor& entry : monitors) {
        const std::string show_key = std::format("widget.{}.show_percentage", entry.id);
        out.push_back(describe(
            boolean(show_key, true, entry.requirements[0]), page, entry.subpage, "Display", "Show value", entry.shown,
            {"percent", "percentage", "number", "label"}
        ));
        Setting value = choice(
            std::format("widget.{}.value", entry.id), entry.first,
            {{entry.first, entry.first_label, ""}, {entry.second, entry.second_label, ""}}, entry.requirements[1]
        );
        value.visible_when = when(show_key, {"true"});
        out.push_back(describe(std::move(value), page, entry.subpage, "Display", "Value", entry.value, entry.keywords));
      }

      // GPU-03: which card, where the machine has both kinds.
      out.push_back(describe(
          choice(
              "widget.gpu.device", "discrete", {{"discrete", "Discrete", ""}, {"integrated", "Integrated", ""}},
              "GPU-03"
          ),
          page, "GPU", "Display", "Graphics card",
          "Which card the widget reports, on a machine with both. A machine with one kind shows that one.",
          {"nvidia", "amd", "intel", "radeon", "dedicated", "hybrid", "igpu", "dgpu"}
      ));

      // Battery, Audio: a glyph with an optional percentage.
      struct Percentage {
        const char* id;
        const char* subpage;
        bool fallback;
        const char* description;
        const char* requirement;
      };
      const Percentage percentages[] = {
          {"battery", "Battery", true, "Show the charge level as a percentage next to the glyph.", "BAT-01"},
          {"audio", "Audio", false, "Show the output volume as a percentage next to the glyph.", "AUD-01"},
      };
      for (const Percentage& entry : percentages) {
        out.push_back(describe(
            boolean(std::format("widget.{}.show_percentage", entry.id), entry.fallback, entry.requirement), page,
            entry.subpage, "Display", "Show percentage", entry.description, {"percent", "value", "number"}
        ));
      }

      // Network
      Setting network_label = boolean("widget.network.show_label", false, "NET-01");
      network_label.enabled_when = when("bar.position", {"top", "bottom"}, "The label is not shown on a vertical bar.");
      out.push_back(describe(
          std::move(network_label), page, "Network", "Display", "Show label",
          "Show the Wi-Fi network name, or \"Ethernet\", next to the glyph.", {"ssid", "name", "wifi"}
      ));

      // Bluetooth: the reference's widget label and its [bluetooth] keys, moved under the
      // widget since Shelly has no Services page (docs/parity/bluetooth.md, point 1).
      Setting bluetooth_label = boolean("widget.bluetooth.show_label", false, "BTW-01");
      bluetooth_label.enabled_when =
          when("bar.position", {"top", "bottom"}, "The label is not shown on a vertical bar.");
      out.push_back(describe(
          std::move(bluetooth_label), page, "Bluetooth", "Display", "Show label",
          "Show the name of the connected device next to the glyph.", {"name", "device", "headphones"}
      ));
      out.push_back(describe(
          boolean("widget.bluetooth.connect_when_enabled", false, "BTW-01"), page, "Bluetooth", "General",
          "Connect devices when Bluetooth turns on",
          "Connect paired, trusted devices when Bluetooth turns on, at start-up, and after resume.",
          {"auto connect", "reconnect", "paired"}
      ));
      out.push_back(describe(
          boolean("widget.bluetooth.connection_notifications", false, "BTW-01"), page, "Bluetooth", "General",
          "Device connection notifications",
          "Show a notification when a device connects or disconnects on its own, or when a connection you start "
          "fails.",
          {"notify", "toast", "connected", "disconnected"}
      ));

      // Clock. The four format keys are the reference's (CLK-01, docs/parity/clock.md).
      out.push_back(describe(
          text("widget.clock.format", "{:%H:%M}", "CLK-01"), page, "Clock", "Format", "Format",
          "What the clock shows, in strftime tokens such as %H:%M. A line break (\\n) gives two lines.",
          {"time", "date", "24 hour", "12 hour", "seconds", "strftime"}
      ));
      out.push_back(describe(
          text("widget.clock.vertical_format", "", "CLK-01"), page, "Clock", "Format", "Format on a vertical bar",
          "Used when the bar is at the left or right. Empty splits the format above at its colons and spaces.",
          {"time", "vertical", "left", "right"}
      ));
      out.push_back(describe(
          text("widget.clock.tooltip_format", "{:%A, %B %d, %Y}", "CLK-01"), page, "Clock", "Format", "Tooltip format",
          "What the tooltip shows. Empty means no tooltip.", {"date", "hover"}
      ));
      Setting clock_zone = text("widget.clock.timezone", "", "CLK-01");
      clock_zone.type = Type::TimeZone;
      out.push_back(describe(
          std::move(clock_zone), page, "Clock", "Format", "Time zone",
          "A zone name such as Europe/Berlin, for a clock in another zone. Empty uses the system's zone.",
          {"timezone", "utc", "world clock"}
      ));

      std::vector<IntChoice> clock_weights = {{0, "Inherit from bar"}};
      for (IntChoice& weight : weight_choices()) {
        clock_weights.push_back(std::move(weight));
      }
      out.push_back(describe(
          integer_choice("widget.clock.font_weight", 0, std::move(clock_weights), "CLK-02"), page, "Clock", "Display",
          "Font boldness", "Weight of the clock text. Overrides the bar's font boldness for this widget only.",
          {"weight", "bold"}
      ));

      // The calendar popup (CLK-04): the reference's [control_center.calendar]
      // show_week_numbers, moved under the clock that opens it (docs/parity/calendar.md,
      // point 3). The date line and its [shell] date_format are gone (D261).
      out.push_back(describe(
          boolean("widget.clock.show_week_numbers", false, "CLK-04"), page, "Clock", "Popup", "Week numbers",
          "Show ISO 8601 week numbers beside the calendar's month grid.", {"calendar", "week", "iso"}
      ));
      // CLK-05: the calendar the popup opens in; its own switch lasts until it closes.
      out.push_back(describe(
          choice("widget.clock.calendar", "ad", {{"ad", "AD", ""}, {"bs", "BS", ""}}, "CLK-05"), page, "Clock", "Popup",
          "Calendar", "Which calendar the popup opens in: AD (Gregorian) or BS (Bikram Sambat).",
          {"bikram sambat", "nepali", "nepal", "gregorian", "ad", "bs", "date"}
      ));

      // Clipboard: the reference's [shell] clipboard_* keys, without the prefix the table
      // name now carries (CLW-03; docs/parity/clipboard.md, points 1 to 4).
      out.push_back(describe(
          boolean("widget.clipboard.enabled", true, "CLW-03"), page, "Clipboard", "General", "Record clipboard history",
          "Record copied text and images, and offer them in the clipboard panel. Off records and stores nothing.",
          {"history", "privacy", "record", "copy"}
      ));
      out.push_back(describe(
          boolean("widget.clipboard.keep_from_closed_apps", true, "CLW-03"), page, "Clipboard", "General",
          "Keep clipboard from closed apps",
          "Keep the last copied item available to paste after the application you copied it from closes.",
          {"persist", "paste", "closed", "quit"}
      ));
      const Condition history_on = when("widget.clipboard.enabled", {"true"}, "Clipboard history is off.");
      Setting history_size = integer("widget.clipboard.history_max_entries", 100, 10, 10000, "CLW-03");
      history_size.step = 10;
      history_size.enabled_when = history_on;
      out.push_back(describe(
          std::move(history_size), page, "Clipboard", "General", "History size",
          "Most unpinned entries kept in clipboard history. Pinned entries do not count.",
          {"entries", "limit", "count", "max"}
      ));
      Setting confirm_clear = boolean("widget.clipboard.confirm_clear_history", true, "CLW-03");
      confirm_clear.enabled_when = history_on;
      out.push_back(describe(
          std::move(confirm_clear), page, "Clipboard", "General", "Confirm clear history",
          "Ask before clearing the history or deleting an unpinned entry. Pinned entries always ask.",
          {"confirm", "delete", "clear"}
      ));
      Setting auto_paste = choice(
          "widget.clipboard.auto_paste", "auto",
          {{"off", "Off", ""},
           {"auto", "Auto", ""},
           {"ctrl_v", "Ctrl+V", ""},
           {"ctrl_shift_v", "Ctrl+Shift+V", ""},
           {"shift_insert", "Shift+Insert", ""}},
          "CLW-03"
      );
      auto_paste.enabled_when = history_on;
      out.push_back(describe(
          std::move(auto_paste), page, "Clipboard", "General", "Auto-paste",
          "Paste a chosen entry into the focused window. Auto uses Ctrl+Shift+V for text and Ctrl+V for images.",
          {"paste", "type", "keyboard", "shortcut"}
      ));
      Setting image_action = text("widget.clipboard.image_action_command", "", "CLW-03");
      image_action.enabled_when = history_on;
      out.push_back(describe(
          std::move(image_action), page, "Clipboard", "General", "Image action command",
          "Command offered on image entries, such as \"gimp {path}\" or \"satty -f -\". {path} is the image file; "
          "without it the image arrives on standard input.",
          {"image", "edit", "screenshot", "command"}
      ));

      // Session
      StringList default_actions;
      for (const std::string_view action : kSessionActions) {
        default_actions.emplace_back(action);
      }
      out.push_back(describe(
          list("widget.session.actions", std::move(default_actions), session_action_choices(), "SES-01"), page,
          "Session", "Actions", "Actions", "Order of the actions in the session panel.",
          {"lock", "log out", "suspend", "reboot", "shut down", "power", "order"}
      ));
      out.push_back(describe(
          list("widget.session.hidden_actions", {}, session_action_choices(), "SES-01"), page, "Session", "Actions",
          "Hidden actions", "Actions left out of the session panel.", {"hide", "remove"}
      ));
      out.push_back(describe(
          choice("widget.session.display", "grid", {{"grid", "Grid", ""}, {"list", "List", ""}}, "SES-02"), page,
          "Session", "Layout", "Display", "Large square buttons, or one action per row.", {"layout", "buttons"}
      ));
      Setting grid_rows = choice(
          "widget.session.grid_rows", "single", {{"single", "Single row", ""}, {"multiple", "Multiple rows", ""}},
          "SES-03"
      );
      grid_rows.visible_when = when("widget.session.display", {"grid"});
      out.push_back(describe(
          std::move(grid_rows), page, "Session", "Layout", "Grid rows",
          "Keep every action in one row, or wrap onto several rows.", {"wrap"}
      ));
      out.push_back(describe(
          boolean("widget.session.open_near_widget", false, "SES-04"), page, "Session", "Layout", "Open near widget",
          "Open the session panel next to the widget instead of centred.", {"placement", "position", "centre"}
      ));
    }

    // The screen positions of the reference's toasts (docs/parity/notifications.md).
    std::vector<Choice> toast_position_choices() {
      return {
          {"top_right", "Top right", ""},     {"top_left", "Top left", ""},
          {"top_center", "Top centre", ""},   {"bottom_right", "Bottom right", ""},
          {"bottom_left", "Bottom left", ""}, {"bottom_center", "Bottom centre", ""},
      };
    }

    // The OSD adds the middle row (docs/parity/osd.md).
    std::vector<Choice> osd_position_choices() {
      std::vector<Choice> choices = toast_position_choices();
      choices.push_back({"center_right", "Centre right", ""});
      choices.push_back({"center_left", "Centre left", ""});
      choices.push_back({"center", "Centre", ""});
      return choices;
    }

    // NOT-01, NOT-02: the reference's [notification] keys (docs/parity/notifications.md),
    // grouped as its own Settings groups them (REF-12).
    void add_notifications(std::vector<Setting>& out) {
      const Page page = Page::Notifications;

      out.push_back(describe(
          boolean("notification.enable_daemon", true, "NOT-01"), page, "", "General", "Notification daemon",
          "Receive notifications from applications. Off leaves them to another notification daemon.",
          {"dbus", "server", "freedesktop"}
      ));
      out.push_back(describe(
          boolean("notification.show_app_name", true, "NOT-02"), page, "", "General", "Show app name",
          "Show the name of the sending application on toasts.", {"application", "sender"}
      ));
      out.push_back(describe(
          boolean("notification.show_actions", true, "NOT-02"), page, "", "General", "Show actions",
          "Show a notification's action buttons on its toast. Clicking a toast still runs its default action.",
          {"buttons", "reply"}
      ));
      out.push_back(describe(
          boolean("notification.show_progress_bar", true, "NOT-02"), page, "", "General", "Show progress bar",
          "Show the time a toast has left, and a still bar on critical ones.", {"countdown", "timeout", "timer"}
      ));
      out.push_back(describe(
          boolean("notification.collapse_on_dismiss", true, "NOT-02"), page, "", "General", "Collapse on dismiss",
          "Slide the remaining toasts together when one leaves. Off keeps each toast where it appeared.",
          {"stack", "gap", "slide"}
      ));

      out.push_back(describe(
          choice("notification.layer", "top", {{"top", "Top", ""}, {"overlay", "Overlay", ""}}, "NOT-02"), page, "",
          "Toasts", "Layer", "Overlay shows toasts above fullscreen applications.", {"fullscreen", "above", "z-order"}
      ));
      out.push_back(describe(
          choice("notification.position", "top_right", toast_position_choices(), "NOT-02"), page, "", "Toasts",
          "Screen position", "Where toasts appear.", {"corner", "placement", "anchor"}
      ));
      out.push_back(describe(
          boolean("notification.newest_on_edge", false, "NOT-02"), page, "", "Toasts", "Newest toast on edge",
          "Put each new toast against the screen edge and push older ones away, instead of adding it at the far "
          "end of the stack.",
          {"order", "stack", "newest", "oldest"}
      ));
      Setting scale = number("notification.scale", 1.0, 0.5, 2.5, "NOT-02");
      scale.unit = "%";
      scale.display_scale = 100.0;
      scale.slider_step = 0.05;
      out.push_back(
          describe(std::move(scale), page, "", "Toasts", "Size", "Scale of toasts.", {"scale", "bigger", "smaller"})
      );
      Setting width = integer("notification.width", 360, 240, 500, "NOT-02");
      width.unit = "px";
      width.step = 10;
      out.push_back(describe(
          std::move(width), page, "", "Toasts", "Width", "Width of a toast before its size is applied.",
          {"wide", "narrow"}
      ));
      Setting toast_x = integer("notification.offset_x", 20, 0, 200, "NOT-02");
      toast_x.unit = "px";
      out.push_back(describe(
          std::move(toast_x), page, "", "Toasts", "Horizontal margin",
          "Distance of toasts from the left or right screen edge.", {"offset", "margin", "gap"}
      ));
      Setting toast_y = integer("notification.offset_y", 8, 0, 200, "NOT-02");
      toast_y.unit = "px";
      out.push_back(describe(
          std::move(toast_y), page, "", "Toasts", "Vertical margin",
          "Distance of toasts from the top or bottom screen edge, or from the bar there.", {"offset", "margin", "gap"}
      ));
      out.push_back(describe(
          integer("notification.max_visible", 0, 0, 20, "NOT-02"), page, "", "Toasts", "Most toasts shown",
          "How many toasts are on screen at once; 0 fills the space there is. The others wait their turn.",
          {"maximum", "limit", "count", "max visible"}
      ));
      Setting toast_opacity = number("notification.background_opacity", 0.97, 0.0, 1.0, "NOT-02");
      toast_opacity.unit = "%";
      toast_opacity.display_scale = 100.0;
      out.push_back(describe(
          std::move(toast_opacity), page, "", "Toasts", "Background opacity",
          "Opacity of the toast background. Text and images stay opaque.", {"transparency", "alpha", "translucent"}
      ));
      out.push_back(describe(
          boolean("notification.border", true, "NOT-02"), page, "", "Toasts", "Border",
          "Draw an outline around toasts.", {"outline"}
      ));
      Setting toast_border_color = color_spec("notification.border_color", "outline_variant", "NOT-02");
      toast_border_color.enabled_when = when("notification.border", {"true"}, "The border is off.");
      out.push_back(describe(
          std::move(toast_border_color), page, "", "Toasts", "Border colour",
          "Outline colour: a palette role or a hex colour. Critical toasts always use the error colour.",
          {"outline", "color", "accent"}
      ));
      Setting toast_border_width = number("notification.border_width", 1.0, 0.0, 6.0, "NOT-02");
      toast_border_width.unit = "px";
      toast_border_width.slider_step = 0.5;
      toast_border_width.enabled_when = when("notification.border", {"true"}, "The border is off.");
      out.push_back(describe(
          std::move(toast_border_width), page, "", "Toasts", "Border width",
          "Outline width; 0 hides it. Critical toasts use at least 3 px.", {"outline", "thickness"}
      ));
      out.push_back(describe(
          boolean("notification.follow_focused_output", false, "NOT-02"), page, "", "Toasts", "Follow focused output",
          "Show each new toast on the monitor with keyboard focus. Toasts already shown stay where they are.",
          {"monitor", "display", "screen", "focus"}
      ));
      Setting toast_monitors = list("notification.monitors", {}, {}, "NOT-02");
      toast_monitors.visible_when = when("notification.follow_focused_output", {"false"});
      out.push_back(describe(
          std::move(toast_monitors), page, "", "Toasts", "Monitors",
          "Monitors that show toasts. With none chosen, every monitor shows them.", {"display", "screen", "output"}
      ));

      out.push_back(describe(
          boolean("notification.group_by_app", true, "NOT-02"), page, "", "History", "Group by application",
          "Group the notification history by the application that sent each notification.", {"bundle", "app"}
      ));
      out.push_back(describe(
          boolean("notification.keep_dismissed_in_history", true, "NOT-02"), page, "", "History",
          "Keep dismissed notifications", "Keep a notification in the history after its toast is dismissed.",
          {"dismiss", "remove"}
      ));
      Setting retention = integer("notification.history_retention_hours", 0, 0, 8760, "NOT-02");
      retention.unit = "h";
      out.push_back(describe(
          std::move(retention), page, "", "History", "Retention period",
          "Remove history entries older than this many hours; 0 keeps them.", {"age", "expire", "clean", "hours"}
      ));

      // Filtering (NOT-07): the order, then the fields of each [notification.filter.<name>].
      out.push_back(describe(
          list("notification.filter_order", {}, {}, "NOT-07"), page, "", "Filtering", "Filters",
          "Per-sender rules for toasts and history. The first enabled filter that matches a notification decides.",
          {"filter", "block", "mute", "rule", "sender", "blacklist"}
      ));
      const auto field = [&](Setting setting, std::string label, std::string description,
                             std::vector<std::string> keywords) {
        Setting described = describe(
            std::move(setting), page, "", "Filtering", std::move(label), std::move(description), std::move(keywords)
        );
        described.control = Control::Custom; // Edited in the filter editor.
        out.push_back(std::move(described));
      };
      field(
          boolean("notification.filter.<name>.enabled", true, "NOT-07"), "Filter enabled",
          "Whether this filter is used.", {"filter"}
      );
      field(
          text("notification.filter.<name>.match", "", "NOT-07"), "App",
          "The application name, desktop entry or category this filter matches, ignoring case. Part of an "
          "application name matches too.",
          {"filter", "application", "sender", "category"}
      );
      field(
          text("notification.filter.<name>.match_content", "", "NOT-07"), "Content pattern",
          "A regular expression searched for in the title or body, ignoring case.", {"filter", "regex", "text"}
      );
      field(
          boolean("notification.filter.<name>.show_toast", true, "NOT-07"), "Show toast",
          "Show a toast for matching notifications.", {"filter", "popup"}
      );
      field(
          boolean("notification.filter.<name>.save_history", true, "NOT-07"), "Save to history",
          "Keep matching notifications in the history.", {"filter"}
      );
      field(
          boolean("notification.filter.<name>.bypass_dnd", false, "NOT-07"), "Bypass Do Not Disturb",
          "Show toasts of matching notifications while Do Not Disturb is on.", {"filter", "dnd"}
      );
      field(
          boolean("notification.filter.<name>.allow_permanent", true, "NOT-07"), "Allow permanent",
          "Let matching notifications stay until dismissed when they ask to. Off closes them after 6 seconds.",
          {"filter", "persistent", "timeout"}
      );
      Setting duration = optional_integer("notification.filter.<name>.override_duration", 0, 3600000, "NOT-07");
      duration.unit = "ms";
      field(
          std::move(duration), "Override duration",
          "How long toasts of matching notifications stay, whatever they ask for. 0 keeps them until dismissed.",
          {"filter", "timeout", "duration"}
      );
      field(
          list(
              "notification.filter.<name>.allowed_urgencies", {},
              {{"low", "Low", ""}, {"normal", "Normal", ""}, {"critical", "Critical", ""}}, "NOT-07"
          ),
          "Allowed urgencies",
          "Urgencies this filter lets through; the others are dropped entirely. None chosen allows all.",
          {"filter", "urgency", "critical", "low"}
      );

      // NTW-01: the widget's own key (docs/parity/notifications.md, Settings).
      out.push_back(describe(
          boolean("widget.notifications.hide_when_no_unread", false, "NTW-01"), Page::Bar, "Notifications", "Display",
          "Hide when nothing is new", "Hide the widget while there are no unread notifications.",
          {"unread", "hide", "empty"}
      ));
    }

    // OSD-01, OSD-02: the reference's [osd] and [osd.kinds] keys (docs/parity/osd.md).
    void add_osd(std::vector<Setting>& out) {
      const Page page = Page::Osd;
      const Condition osd_on = when("osd.enabled", {"true"}, "The OSD is off.");
      const auto general = [&](Setting setting, std::string label, std::string description,
                               std::vector<std::string> keywords) {
        if (!setting.enabled_when) {
          setting.enabled_when = osd_on;
        }
        out.push_back(describe(
            std::move(setting), page, "", "General", std::move(label), std::move(description), std::move(keywords)
        ));
      };

      out.push_back(describe(
          boolean("osd.enabled", true, "OSD-01"), page, "", "General", "Enable OSD",
          "Show a small display when volume, brightness and the other kinds below change. Off shows none.",
          {"on-screen display", "hud", "overlay", "popup"}
      ));
      general(
          choice(
              "osd.orientation", "horizontal", {{"horizontal", "Horizontal", ""}, {"vertical", "Vertical", ""}},
              "OSD-01"
          ),
          "Orientation", "Layout of an OSD with a level bar. Text OSDs stay horizontal.", {"vertical", "slider"}
      );
      general(
          choice("osd.position", "top_center", osd_position_choices(), "OSD-01"), "Screen position",
          "Where a horizontal OSD appears.", {"corner", "placement", "anchor"}
      );
      general(
          choice("osd.position_vertical", "top_center", osd_position_choices(), "OSD-01"), "Vertical position",
          "Where an OSD appears when the orientation is vertical.", {"corner", "placement", "anchor"}
      );
      Setting delay = integer("osd.hide_delay_ms", 1400, 250, 10000, "OSD-01");
      delay.unit = "ms";
      delay.step = 50;
      general(std::move(delay), "Hide delay", "How long an OSD stays after the last change.", {"timeout", "duration"});
      Setting osd_scale = number("osd.scale", 1.0, 0.5, 2.5, "OSD-01");
      osd_scale.unit = "%";
      osd_scale.display_scale = 100.0;
      osd_scale.slider_step = 0.05;
      general(std::move(osd_scale), "Scale", "Size of the OSD.", {"size", "bigger", "smaller"});
      Setting osd_x = integer("osd.offset_x", 20, 0, 200, "OSD-01");
      osd_x.unit = "px";
      general(
          std::move(osd_x), "Horizontal margin", "Distance from the left or right screen edge.", {"offset", "margin"}
      );
      Setting osd_y = integer("osd.offset_y", 8, 0, 200, "OSD-01");
      osd_y.unit = "px";
      general(
          std::move(osd_y), "Vertical margin", "Distance from the top or bottom screen edge.", {"offset", "margin"}
      );
      Setting osd_opacity = number("osd.background_opacity", 0.97, 0.0, 1.0, "OSD-01");
      osd_opacity.unit = "%";
      osd_opacity.display_scale = 100.0;
      general(
          std::move(osd_opacity), "Background opacity", "Opacity of the OSD background.",
          {"transparency", "alpha", "translucent"}
      );
      general(boolean("osd.border", true, "OSD-01"), "Border", "Draw an outline around the OSD.", {"outline"});
      Setting osd_border_color = color_spec("osd.border_color", "outline_variant", "OSD-01");
      osd_border_color.enabled_when = when("osd.border", {"true"}, "The border is off.");
      general(
          std::move(osd_border_color), "Border colour", "Outline colour: a palette role or a hex colour.",
          {"outline", "color", "accent"}
      );
      Setting osd_border_width = number("osd.border_width", 1.0, 0.0, 6.0, "OSD-01");
      osd_border_width.unit = "px";
      osd_border_width.slider_step = 0.5;
      osd_border_width.enabled_when = when("osd.border", {"true"}, "The border is off.");
      general(std::move(osd_border_width), "Border width", "Outline width; 0 hides it.", {"outline", "thickness"});
      general(
          boolean("osd.follow_focused_output", false, "OSD-01"), "Follow focused output",
          "Show the OSD on the monitor with keyboard focus. One already shown stays where it is.",
          {"monitor", "display", "screen", "focus"}
      );
      Setting osd_monitors = list("osd.monitors", {}, {}, "OSD-01");
      osd_monitors.visible_when = when("osd.follow_focused_output", {"false"});
      general(
          std::move(osd_monitors), "Monitors", "Monitors that show the OSD. With none chosen, every monitor shows it.",
          {"display", "screen", "output"}
      );

      struct Kind {
        const char* key;
        const char* label;
        const char* description;
        std::vector<std::string> keywords;
      };
      const Kind kinds[] = {
          {"osd.kinds.volume",
           "Volume",
           "Show the OSD when the output or input volume changes.",
           {"audio", "sound", "speaker", "microphone"}},
          {"osd.kinds.volume_output",
           "Output volume",
           "Show the OSD when the speaker volume or device changes.",
           {"audio", "speaker", "sink"}},
          {"osd.kinds.volume_input",
           "Input volume",
           "Show the OSD when the microphone volume or device changes.",
           {"audio", "microphone", "mic", "source"}},
          {"osd.kinds.brightness",
           "Brightness",
           "Show the OSD when the screen brightness changes.",
           {"backlight", "display"}},
          {"osd.kinds.bluetooth", "Bluetooth", "Show the OSD when Bluetooth turns on or off.", {"bt", "adapter"}},
          {"osd.kinds.power_profile",
           "Power profile",
           "Show the OSD when the power profile changes.",
           {"performance", "balanced", "power saver"}},
          {"osd.kinds.nightlight",
           "Night light",
           "Show the OSD when night light turns on or off.",
           {"night light", "gamma", "warm"}},
          {"osd.kinds.dnd",
           "Do Not Disturb",
           "Show the OSD when Do Not Disturb turns on or off.",
           {"dnd", "notifications", "silence"}},
          {"osd.kinds.lock_keys",
           "Lock keys",
           "Show the OSD when Caps Lock, Num Lock or Scroll Lock changes.",
           {"caps lock", "num lock", "scroll lock", "keyboard"}},
      };
      for (const Kind& kind : kinds) {
        Setting setting = boolean(kind.key, true, "OSD-02");
        const std::string_view key = kind.key;
        if (key == "osd.kinds.volume_output" || key == "osd.kinds.volume_input") {
          setting.visible_when = when("osd.kinds.volume", {"true"});
        }
        setting.enabled_when = osd_on;
        out.push_back(describe(std::move(setting), page, "", "Kinds", kind.label, kind.description, kind.keywords));
      }
    }

    // WALL-01, WALL-02: the reference's [wallpaper], [wallpaper.automation] and [backdrop]
    // keys (docs/parity/wallpaper.md), in WALL-02's four groups (point 3).
    void add_wallpaper(std::vector<Setting>& out) {
      const Page page = Page::Wallpaper;

      out.push_back(describe(
          boolean("wallpaper.enabled", true, "WALL-01"), page, "", "General", "Show wallpaper",
          "Draw the wallpaper behind the windows on every monitor. Off leaves the background to another program.",
          {"background", "desktop", "image"}
      ));
      Setting folder = text("wallpaper.directory", "", "WALL-02");
      folder.control = Control::FolderField;
      out.push_back(describe(
          std::move(folder), page, "", "General", "Wallpaper folder",
          "Folder the picker and the slideshow take images from. Empty uses your Pictures folder.",
          {"directory", "path", "pictures", "images"}
      ));
      out.push_back(describe(
          choice(
              "wallpaper.fill_mode", "crop",
              {{"center", "Center", ""},
               {"crop", "Crop", ""},
               {"fit", "Fit", ""},
               {"stretch", "Stretch", ""},
               {"repeat", "Repeat", ""},
               {"span", "Span", ""}},
              "WALL-02"
          ),
          page, "", "General", "Fill mode",
          "How a wallpaper fits the screen. Span stretches one image across all monitors.",
          {"scale", "aspect", "zoom", "tile", "cover"}
      ));
      out.push_back(describe(
          color_spec("wallpaper.fill_color", "surface", "WALL-07"), page, "", "General", "Fill colour",
          "Shown around a wallpaper that does not cover the screen, and when none is chosen. A palette role or a "
          "hex colour.",
          {"color", "background", "letterbox", "solid"}
      ));
      out.push_back(describe(
          boolean("wallpaper.per_monitor_directories", false, "WALL-02"), page, "", "General", "Per-monitor folders",
          "Give each monitor its own wallpaper folder. The picker then sets the wallpaper of its own monitor only.",
          {"monitor", "display", "screen", "directory"}
      ));
      Setting monitor_folder = text("wallpaper.monitor.<name>.directory", "", "WALL-02");
      monitor_folder.control = Control::Custom; // Edited in the per-monitor folder list.
      monitor_folder.visible_when = when("wallpaper.per_monitor_directories", {"true"});
      out.push_back(describe(
          std::move(monitor_folder), page, "", "General", "Monitor folder",
          "This monitor's wallpaper folder. Empty uses the wallpaper folder above.",
          {"monitor", "display", "screen", "directory"}
      ));

      // Transitions
      std::vector<Choice> effects;
      StringList all_effects;
      for (const wallpaper::TransitionInfo& info : wallpaper::kTransitions) {
        effects.push_back({std::string{info.name}, std::string{info.label}, ""});
        all_effects.emplace_back(info.name);
      }
      Setting pool = list("wallpaper.transition", std::move(all_effects), std::move(effects), "WALL-02");
      pool.control = Control::Chips;
      out.push_back(describe(
          std::move(pool), page, "", "Transitions", "Transition",
          "Effects a wallpaper change picks from at random. With none chosen, wallpapers change without a "
          "transition.",
          {"effect", "animation", "fade", "wipe"}
      ));
      Setting duration = number("wallpaper.transition_duration", 1500.0, 100.0, 30000.0, "WALL-02");
      duration.unit = "ms";
      duration.slider_step = 100.0;
      out.push_back(describe(
          std::move(duration), page, "", "Transitions", "Duration", "How long a transition between wallpapers lasts.",
          {"speed", "length", "time", "animation"}
      ));
      Setting smoothness = number("wallpaper.edge_smoothness", 0.3, 0.0, 1.0, "WALL-02");
      smoothness.unit = "%";
      smoothness.display_scale = 100.0;
      out.push_back(describe(
          std::move(smoothness), page, "", "Transitions", "Edge smoothness",
          "How soft the moving edge of a transition is.", {"feather", "soft", "blur"}
      ));
      out.push_back(describe(
          boolean("wallpaper.transition_on_startup", false, "WALL-08"), page, "", "Transitions",
          "Transition on startup", "Fade the first wallpaper in when Shelly starts, instead of showing it at once.",
          {"startup", "login", "animate"}
      ));
      out.push_back(describe(
          boolean("wallpaper.sync_transitions", true, "WALL-02"), page, "", "Transitions",
          "Same effect on all monitors", "Use one effect on every monitor for each change.",
          {"sync", "monitor", "display"}
      ));

      // Slideshow
      const Condition slideshow_on = when("wallpaper.automation.enabled", {"true"}, "The slideshow is off.");
      out.push_back(describe(
          boolean("wallpaper.automation.enabled", false, "WALL-02"), page, "", "Slideshow", "Auto slideshow",
          "Change the wallpaper on a timer, and pick a new one when Shelly starts.",
          {"automation", "rotate", "cycle", "timer"}
      ));
      Setting interval = integer("wallpaper.automation.interval_seconds", 1800, 1, 86400, "WALL-02");
      interval.unit = "s";
      interval.step = 60;
      interval.as_duration = true;
      interval.enabled_when = slideshow_on;
      out.push_back(describe(
          std::move(interval), page, "", "Slideshow", "Slideshow interval",
          "Time between wallpaper changes. Any change, also from the picker, starts it again.",
          {"automation", "rotate", "timer", "minutes"}
      ));
      Setting order = choice(
          "wallpaper.automation.order", "random", {{"random", "Random", ""}, {"alphabetical", "Alphabetical", ""}},
          "WALL-02"
      );
      order.enabled_when = slideshow_on;
      out.push_back(describe(
          std::move(order), page, "", "Slideshow", "Order",
          "Random shows every image once before repeating one. Alphabetical goes through them by name.",
          {"shuffle", "sort", "sequence"}
      ));
      out.push_back(describe(
          boolean("wallpaper.automation.recursive", false, "WALL-02"), page, "", "Slideshow", "Include sub-folders",
          "Take images from the folders inside the wallpaper folder too, in the slideshow and the picker.",
          {"recursive", "subdirectories", "nested"}
      ));
      Setting pause = boolean("wallpaper.automation.pause_on_fullscreen", false, "WALL-02");
      pause.enabled_when = slideshow_on;
      out.push_back(describe(
          std::move(pause), page, "", "Slideshow", "Pause while a window is fullscreen",
          "Hold the slideshow while a window is fullscreen, such as a game or a video.",
          {"game", "video", "fullscreen", "hold"}
      ));

      // Backdrop
      const Condition backdrop_on = when("backdrop.enabled", {"true"}, "The backdrop is off.");
      out.push_back(describe(
          boolean("backdrop.enabled", false, "WALL-02"), page, "", "Backdrop", "Backdrop",
          "Draw a blurred, tinted copy of the wallpaper for niri's overview. niri needs a layer rule placing "
          "shelly-backdrop within its backdrop.",
          {"overview", "niri", "blur"}
      ));
      Setting blur = number("backdrop.blur_intensity", 0.5, 0.0, 1.0, "WALL-02");
      blur.unit = "%";
      blur.display_scale = 100.0;
      blur.enabled_when = backdrop_on;
      out.push_back(describe(
          std::move(blur), page, "", "Backdrop", "Blur intensity", "How strongly the backdrop is blurred.",
          {"overview", "niri", "soft"}
      ));
      Setting tint = number("backdrop.tint_intensity", 0.3, 0.0, 1.0, "WALL-02");
      tint.unit = "%";
      tint.display_scale = 100.0;
      tint.enabled_when = backdrop_on;
      out.push_back(describe(
          std::move(tint), page, "", "Backdrop", "Tint intensity",
          "How strongly the backdrop is tinted with the surface colour.", {"overview", "niri", "darken", "dim"}
      ));
    }

    void add_launcher(std::vector<Setting>& out) {
      out.push_back(describe(
          choice("launcher.display", "list", {{"list", "List", ""}, {"grid", "Grid", ""}}, "LCH-01"), Page::Launcher,
          "", "Launcher", "Display",
          "List shows icon, name and description per row. Grid shows icons with names underneath.",
          {"layout", "apps", "applications"}
      ));
      out.push_back(describe(
          boolean("launcher.recent_first", false, "LCH-09"), Page::Launcher, "", "Launcher", "Recent first",
          "With nothing typed, list the applications you have launched first, most used at the top. Off, the list "
          "is alphabetical.",
          {"sort", "order", "alphabetical", "usage", "recent", "frequent"}
      ));
    }

    // LOCK-07: the reference's [lockscreen] keys (docs/parity/lockscreen.md), in its four
    // groups. Like the OSD's (D178), every row but the switch is disabled while the lock
    // screen is off, rather than hidden.
    void add_lockscreen(std::vector<Setting>& out) {
      const Page page = Page::LockScreen;
      const Condition lock_on = when("lockscreen.enabled", {"true"}, "The lock screen is off.");
      const auto add = [&](Setting setting, const char* group, const char* label, const char* description,
                           std::vector<std::string> keywords) {
        if (setting.key != "lockscreen.enabled") {
          setting.enabled_when = lock_on;
        }
        out.push_back(describe(std::move(setting), page, "", group, label, description, std::move(keywords)));
      };

      // General
      add(boolean("lockscreen.enabled", true, "LOCK-07"), "General", "Lock screen",
          "Lock the session with Shelly's lock screen. Off, nothing locks it and Lock leaves the session panel.",
          {"lock", "security", "password", "session"});
      add(boolean("lockscreen.lock_before_suspend", true, "LOCK-07"), "General", "Lock before suspend",
          "Lock the session before the machine sleeps: lid closed, Suspend, or a suspend started elsewhere.",
          {"sleep", "lid", "suspend", "hibernate"});
      add(boolean("lockscreen.dnd", false, "LOCK-07"), "General", "Do Not Disturb while locked",
          "Turn Do Not Disturb on while the session is locked; it goes back to what it was afterwards.",
          {"dnd", "notifications", "silence"});
      Setting grace = integer("lockscreen.grace_period_seconds", 0, 0, 60, "LOCK-07");
      grace.unit = "s";
      add(std::move(grace), "General", "Grace period",
          "For this long after locking, any key or mouse movement unlocks without a password. 0 always asks for it.",
          {"passwordless", "delay", "timeout"});
      add(list("lockscreen.monitors", {}, {}, "LOCK-07"), "General", "Monitors",
          "Monitors that show the lock screen; the others stay black. With none chosen, every monitor shows it.",
          {"display", "screen", "output"});

      // Authentication
      add(boolean("lockscreen.fingerprint", true, "LOCK-07"), "Authentication", "Fingerprint unlock",
          "Also unlock with a fingerprint reader, through fprintd.", {"fprintd", "biometric", "finger"});
      add(boolean("lockscreen.allow_empty_password", false, "LOCK-07"), "Authentication", "Empty password",
          "Let Enter submit an empty password, for security keys and other passwordless PAM setups. Off, a stray "
          "Enter cannot count as a failed attempt.",
          {"security key", "pam", "passwordless"});

      // Background
      add(boolean("lockscreen.blurred_desktop", false, "LOCK-07"), "Background", "Desktop capture",
          "Use a snapshot of the desktop as the background instead of the wallpaper.",
          {"screenshot", "snapshot", "screencopy"});
      Setting image = text("lockscreen.wallpaper", "", "LOCK-07");
      image.control = Control::FileField;
      image.visible_when = when("lockscreen.blurred_desktop", {"false"});
      add(std::move(image), "Background", "Wallpaper",
          "An image for the lock screen. Empty uses each monitor's desktop wallpaper.",
          {"background", "image", "picture"});
      Setting blur = number("lockscreen.blur_intensity", 0.5, 0.0, 1.0, "LOCK-07");
      blur.unit = "%";
      blur.display_scale = 100.0;
      add(std::move(blur), "Background", "Blur intensity", "How strongly the background is blurred.",
          {"soft", "frosted"});
      Setting tint = number("lockscreen.tint_intensity", 0.3, 0.0, 1.0, "LOCK-07");
      tint.unit = "%";
      tint.display_scale = 100.0;
      add(std::move(tint), "Background", "Tint intensity", "How strongly the tint colour covers the background.",
          {"darken", "dim", "overlay"});
      add(color_spec("lockscreen.tint_color", "surface", "LOCK-07"), "Background", "Tint colour",
          "Colour laid over the background: a palette role or a hex colour.", {"color", "overlay", "accent"});

      // Transition
      std::vector<Choice> effects;
      StringList all_effects;
      for (const wallpaper::TransitionInfo& info : wallpaper::kTransitions) {
        effects.push_back({std::string{info.name}, std::string{info.label}, ""});
        all_effects.emplace_back(info.name);
      }
      Setting pool = list("lockscreen.transition", std::move(all_effects), std::move(effects), "LOCK-07");
      pool.control = Control::Chips;
      add(std::move(pool), "Transition", "Transition",
          "Effects the lock and unlock animation picks from at random. With none chosen, the screen locks at once.",
          {"effect", "animation", "fade", "wipe"});
      Setting duration = number("lockscreen.transition_duration", 1500.0, 100.0, 30000.0, "LOCK-07");
      duration.unit = "ms";
      duration.slider_step = 100.0;
      add(std::move(duration), "Transition", "Duration", "How long the lock and unlock animation lasts.",
          {"speed", "length", "time", "animation"});
      Setting smoothness = number("lockscreen.edge_smoothness", 0.3, 0.0, 1.0, "LOCK-07");
      smoothness.unit = "%";
      smoothness.display_scale = 100.0;
      add(std::move(smoothness), "Transition", "Edge smoothness", "How soft the moving edge of the animation is.",
          {"feather", "soft", "blur"});
    }

    // NL-01 to NL-04: the reference's [nightlight] keys (docs/parity/nightlight.md). Like the
    // other pages (D178, D216), the rows under the switch are disabled while it is off.
    void add_night_light(std::vector<Setting>& out) {
      const Page page = Page::NightLight;
      const char* group = "Night light";
      const Condition on = when("nightlight.enabled", {"true"}, "Night light is off.");

      out.push_back(describe(
          boolean("nightlight.enabled", false, "NL-01"), page, "", group, "Night light",
          "Warm the screens' colours at night, following the schedule below.",
          {"blue light", "warm", "colour temperature", "redshift", "gamma", "evening"}
      ));
      Setting force = boolean("nightlight.force", false, "NL-02");
      force.enabled_when = on;
      out.push_back(describe(
          std::move(force), page, "", group, "Always on", "Hold the night temperature now and ignore the schedule.",
          {"force", "manual", "override"}
      ));
      // Point 1: one range for the file and the slider, the one the colour maths accepts.
      const auto temperature = [&](const char* key, std::int64_t fallback, const char* requirement) {
        Setting setting =
            integer(key, fallback, night_light::kTemperatureMin, night_light::kTemperatureMax, requirement);
        setting.control = Control::Slider;
        setting.unit = "K";
        setting.slider_step = night_light::kTemperatureGap;
        setting.enabled_when = on;
        return setting;
      };
      out.push_back(describe(
          temperature("nightlight.temperature_day", 6500, "NL-03"), page, "", group, "Day temperature",
          "Colour temperature in the day. 6500 K leaves colours as they are.", {"kelvin", "daytime"}
      ));
      out.push_back(describe(
          temperature("nightlight.temperature_night", 4000, "NL-04"), page, "", group, "Night temperature",
          "Colour temperature at night: lower is warmer. Always at least 100 K below the day temperature.",
          {"kelvin", "evening", "warmth"}
      ));
    }

    // [location] is shared: the Weather widget's picker writes the place, the Night Light page
    // edits the schedule (WX-04, NL-05, NL-06).
    void add_location(std::vector<Setting>& out) {
      Setting name = text("location.name", "", "WX-01");
      name.control = Control::Custom;
      out.push_back(describe(
          std::move(name), Page::Bar, "Weather", "Location", "Location",
          "Place used for weather and for sunrise and sunset. Chosen with the location search.",
          {"city", "place", "town", "coordinates"}
      ));
      out.push_back(describe(
          optional_number("location.latitude", -90.0, 90.0, "WX-04"), Page::Bar, "Weather", "Location", "Latitude",
          "Latitude of the chosen place in degrees. Written by the location search.", {"coordinates"}
      ));
      out.push_back(describe(
          optional_number("location.longitude", -180.0, 180.0, "WX-04"), Page::Bar, "Weather", "Location", "Longitude",
          "Longitude of the chosen place in degrees. Written by the location search.", {"coordinates"}
      ));

      // Only night light follows the schedule: its rows wait for it, as the others do.
      const Condition night_light_on = when("nightlight.enabled", {"true"}, "Night light is off.");
      Setting custom = boolean("location.custom_schedule", false, "NL-05");
      custom.enabled_when = night_light_on;
      custom.control = Control::Segmented;
      custom.choices = {{"false", "Sunrise and sunset", ""}, {"true", "Custom times", ""}};
      out.push_back(describe(
          std::move(custom), Page::NightLight, "", "Schedule", "Schedule",
          "Follow sunrise and sunset at the weather location, or use fixed times.", {"sunrise", "sunset", "times"}
      ));
      Setting sunset = time_of_day("location.sunset", "20:30", "NL-06");
      sunset.visible_when = when("location.custom_schedule", {"true"});
      sunset.enabled_when = night_light_on;
      out.push_back(describe(
          std::move(sunset), Page::NightLight, "", "Schedule", "Night starts",
          "Time the night temperature takes over, as HH:MM.", {"sunset", "evening"}
      ));
      Setting sunrise = time_of_day("location.sunrise", "07:30", "NL-06");
      sunrise.visible_when = when("location.custom_schedule", {"true"});
      sunrise.enabled_when = night_light_on;
      out.push_back(describe(
          std::move(sunrise), Page::NightLight, "", "Schedule", "Day starts",
          "Time the day temperature takes over, as HH:MM.", {"sunrise", "morning"}
      ));
    }

    void add_power(std::vector<Setting>& out) {
      // One block per power source, so each [power.*] table is written in one piece.
      struct Source {
        const char* table;
        const char* group;
        const char* on;   // "on battery"
        const char* when; // When the two values of PWR-05 to PWR-08 are applied.
        std::int64_t screen_off;
        std::int64_t suspend;
        const char* requirements[4]; // Screen off, suspend, refresh rate, power profile.
      };
      const Source sources[] = {
          {"battery",
           "On battery",
           "on battery",
           "when the charger is unplugged and when Shelly starts",
           300,
           900,
           {"PWR-01", "PWR-02", "PWR-05", "PWR-06"}},
          {"plugged_in",
           "Plugged in",
           "on mains power",
           "when the charger is plugged in and when Shelly starts",
           600,
           0,
           {"PWR-03", "PWR-04", "PWR-07", "PWR-08"}},
      };
      const std::vector<std::string> idle_keywords = {"idle",  "timeout", "sleep",   "dpms",
                                                      "blank", "lock",    "display", "monitor"};
      for (const Source& source : sources) {
        const auto key = [&source](std::string_view name) { return std::format("power.{}.{}", source.table, name); };

        // PWR-17: screen-off is also the time to lock; PWR-12: suspend locks first.
        Setting screen_off =
            integer_choice(key("screen_off_after"), source.screen_off, timeout_choices(), source.requirements[0]);
        screen_off.unit = "s";
        out.push_back(describe(
            std::move(screen_off), Page::Power, "", source.group, "Turn screen off after",
            std::format("Idle time {} before the screens turn off. The session locks 2 seconds later.", source.on),
            idle_keywords
        ));
        Setting suspend =
            integer_choice(key("suspend_after"), source.suspend, timeout_choices(), source.requirements[1]);
        suspend.unit = "s";
        out.push_back(describe(
            std::move(suspend), Page::Power, "", source.group, "Suspend after",
            std::format("Idle time {} before the machine suspends.", source.on), idle_keywords
        ));

        // PWR-05, PWR-07: whole hertz; 0 leaves the rate as it is. Which rates there are
        // depends on the panel, so Settings fills the list (PWR-32) and the file takes any.
        Setting rate = integer(key("refresh_rate"), 0, 1, 1000, source.requirements[2]);
        rate.also_allowed = {0};
        rate.control = Control::Dropdown;
        rate.unit = "Hz";
        out.push_back(describe(
            std::move(rate), Page::Power, "", source.group, "Refresh rate",
            std::format("Built-in display's rate {}. Set {}.", source.on, source.when),
            {"hz", "hertz", "display", "monitor", "screen", "laptop", "charger", "battery saver"}
        ));

        // PWR-06, PWR-08: power-profiles-daemon's three profiles, as the Battery popup names them.
        Setting profile = choice(
            key("power_profile"), "unchanged",
            {{"unchanged", "Don't change", ""},
             {"power-saver", "Power Saver", ""},
             {"balanced", "Balanced", ""},
             {"performance", "Performance", ""}},
            source.requirements[3]
        );
        profile.control = Control::Dropdown;
        out.push_back(describe(
            std::move(profile), Page::Power, "", source.group, "Power profile",
            std::format("Power profile {}. Set {}.", source.on, source.when),
            {"power saver", "balanced", "performance", "power-profiles-daemon", "charger", "battery saver"}
        ));
      }
    }

    // §6.11, SND-01 to SND-05: one sound file for each event. The three with a default are
    // the owner's files, installed in the data directory's sounds folder, which a bare
    // file name refers to (SND-10); an empty value is no sound.
    void add_sounds(std::vector<Setting>& out) {
      struct Sound {
        const char* key;
        const char* fallback;
        const char* label;
        const char* description;
        std::vector<std::string> keywords;
        const char* requirement;
      };
      const Sound sounds[] = {
          {"sounds.startup",
           "",
           "Startup",
           "Played once when the session starts.",
           {"login", "boot", "welcome", "chime"},
           "SND-01"},
          {"sounds.shutdown",
           "",
           "Shutdown",
           "Played when the machine powers off or restarts.",
           {"power off", "restart", "reboot", "goodbye"},
           "SND-02"},
          {"sounds.usb_insert",
           "usb_insert.wav",
           "USB device connected",
           "Played when a USB device is plugged in.",
           {"usb", "insert", "plug", "hardware", "device"},
           "SND-03"},
          {"sounds.usb_remove",
           "usb_remove.wav",
           "USB device removed",
           "Played when a USB device is pulled out.",
           {"usb", "remove", "unplug", "eject", "hardware", "device"},
           "SND-04"},
          {"sounds.notification",
           "notification.wav",
           "Notification",
           "Played when a notification appears.",
           {"toast", "alert", "ding", "bell", "message"},
           "SND-05"},
      };
      for (const Sound& entry : sounds) {
        Setting setting = text(entry.key, entry.fallback, entry.requirement);
        setting.control = Control::SoundField;
        std::vector<std::string> keywords = entry.keywords;
        keywords.insert(keywords.end(), {"sound", "audio", "wav", "play", "file"});
        out.push_back(describe(
            std::move(setting), Page::Sounds, "", "Events", entry.label, entry.description, std::move(keywords)
        ));
      }
    }

    // ---- Milestones ----------------------------------------------------------------------------
    //
    // Which milestone builds each setting's feature (requirements §10, docs/IMPLEMENTATION_PLAN.md).
    // Settings shows a setting only from that milestone on (kBuiltMilestone). The first
    // matching prefix wins. Since M9 every milestone is built (D235).

    int milestone_of(const Setting& setting) {
      // The eye of the widget editor (SET-33) exists for every widget from M2.
      if (setting.key.starts_with("widget.") && setting.key.ends_with(".visible")) {
        return 2;
      }
      struct Prefix {
        std::string_view prefix;
        int milestone;
      };
      constexpr Prefix kPrefixes[] = {
          {"appearance.", 2},
          {"bar.autohide", 9}, // Off works since M1; On and Smart are M9 (BAR-14, BAR-15).
          {"bar.", 1},
          {"widget.workspaces.", 1},
          {"widget.active_window.", 1},
          {"widget.clock.show_week_numbers", 4}, // The calendar popup (CLK-04).
          {"widget.clock.calendar", 9},          // Bikram Sambat, after M9 (CLK-05).
          {"widget.clock.", 1},
          {"widget.weather.", 3},
          {"widget.cpu.value", 9}, // The second value of each, and the GPU widget: after M9 (SYS-03).
          {"widget.ram.value", 9},
          {"widget.gpu.", 9},
          {"widget.disk.", 9},
          {"widget.cpu.", 3},
          {"widget.ram.", 3},
          {"widget.network.", 3},
          {"widget.bluetooth.connection_notifications", 5}, // Needs toasts (M5).
          {"widget.bluetooth.", 3},
          {"widget.battery.", 3},
          {"widget.audio.", 3},
          {"widget.launcher.", 4},
          {"widget.session.", 4},
          {"widget.clipboard.", 4},
          {"widget.notifications.", 5},
          {"notification.", 5},
          {"osd.kinds.nightlight", 8}, // Night light arrives with M8.
          {"osd.", 5},
          {"nightlight.", 8},
          {"widget.wallpaper.", 6},
          {"wallpaper.", 6},
          {"backdrop.", 6},
          {"launcher.", 4},
          {"lockscreen.", 7},
          {"location.name", 3},
          {"location.latitude", 3},
          {"location.longitude", 3},
          {"location.", 8},
          {"power.", 8},
          {"sounds.", 9}, // After M9, on the owner's request (D277).
      };
      for (const Prefix& entry : kPrefixes) {
        if (setting.key.starts_with(entry.prefix)) {
          return entry.milestone;
        }
      }
      return 0; // Unknown: the schema test requires every setting to be listed above.
    }

    // ---- Validation helpers ------------------------------------------------------------------

    std::string_view value_kind(const Value& value) {
      struct Visitor {
        std::string_view operator()(std::monostate) const { return "nothing"; }
        std::string_view operator()(bool) const { return "a boolean"; }
        std::string_view operator()(std::int64_t) const { return "an integer"; }
        std::string_view operator()(double) const { return "a number"; }
        std::string_view operator()(const std::string&) const { return "a string"; }
        std::string_view operator()(const StringList&) const { return "a list of strings"; }
      };
      return std::visit(Visitor{}, value);
    }

    std::string_view expected_kind(Type type) {
      switch (type) {
      case Type::Bool:
        return "true or false";
      case Type::Int:
        return "an integer";
      case Type::Float:
        return "a number";
      case Type::String:
        return "a string";
      case Type::Enum:
        return "a string";
      case Type::Color:
        return "a colour such as \"#0B0B0E\"";
      case Type::ColorSpec:
        return "a palette role such as \"primary\" or a colour such as \"#0B0B0E\"";
      case Type::Time:
        return "a time such as \"07:30\"";
      case Type::TimeZone:
        return "a time zone name such as \"Europe/Berlin\"";
      case Type::List:
        return "a list of strings";
      }
      return "a value";
    }

    std::string format_number(double value) {
      if (std::nearbyint(value) == value && std::abs(value) < 1e15) {
        return std::format("{}", static_cast<std::int64_t>(value));
      }
      return std::format("{}", value);
    }

    std::string join_choices(const Setting& setting) {
      std::string out;
      const auto append = [&out](const std::string& item) {
        if (!out.empty()) {
          out += ", ";
        }
        out += item;
      };
      for (const Choice& entry : setting.choices) {
        append(std::format("\"{}\"", entry.value));
      }
      for (const IntChoice& entry : setting.int_choices) {
        append(std::format("{}", entry.value));
      }
      return out;
    }

    // Empty means the system's zone. Anything else has to be a name the system's
    // time-zone database has.
    bool is_known_time_zone(const std::string& name) {
      if (name.empty()) {
        return true;
      }
      GTimeZone* zone = g_time_zone_new_identifier(name.c_str());
      if (zone == nullptr) {
        return false;
      }
      g_time_zone_unref(zone);
      return true;
    }

    bool is_time_of_day(std::string_view text) {
      const auto digit = [](char c) { return c >= '0' && c <= '9'; };
      if (text.size() != 5
          || text[2] != ':'
          || !digit(text[0])
          || !digit(text[1])
          || !digit(text[3])
          || !digit(text[4])) {
        return false;
      }
      const int hours = (text[0] - '0') * 10 + (text[1] - '0');
      const int minutes = (text[3] - '0') * 10 + (text[4] - '0');
      return hours <= 23 && minutes <= 59;
    }

    Checked rejected(const Setting& setting, std::string message) {
      const std::string fallback = to_toml_literal(setting.fallback);
      message += fallback.empty() ? "; leaving it unset" : std::format("; using the default {}", fallback);
      return Checked{Checked::Outcome::Rejected, setting.fallback, std::move(message)};
    }

    Checked accepted(Value value) { return Checked{Checked::Outcome::Ok, std::move(value), {}}; }

    Checked check_integer(const Setting& setting, std::int64_t value) {
      if (!setting.int_choices.empty()) {
        const bool known =
            std::ranges::any_of(setting.int_choices, [value](const IntChoice& entry) { return entry.value == value; });
        if (!known) {
          return rejected(setting, std::format("{} is not one of {}", value, join_choices(setting)));
        }
        return accepted(value);
      }
      if (std::ranges::find(setting.also_allowed, value) != setting.also_allowed.end()) {
        return accepted(value);
      }
      if (setting.minimum && static_cast<double>(value) < *setting.minimum) {
        const auto minimum = static_cast<std::int64_t>(*setting.minimum);
        return Checked{
            Checked::Outcome::Adjusted, minimum,
            std::format("{} is below the minimum {}; using {}", value, minimum, minimum)
        };
      }
      if (setting.maximum && static_cast<double>(value) > *setting.maximum) {
        const auto maximum = static_cast<std::int64_t>(*setting.maximum);
        return Checked{
            Checked::Outcome::Adjusted, maximum,
            std::format("{} is above the maximum {}; using {}", value, maximum, maximum)
        };
      }
      return accepted(value);
    }

    Checked check_number(const Setting& setting, double value) {
      if (!std::isfinite(value)) {
        return rejected(setting, "the value is not a finite number");
      }
      if (setting.minimum && value < *setting.minimum) {
        return Checked{
            Checked::Outcome::Adjusted, *setting.minimum,
            std::format(
                "{} is below the minimum {}; using {}", format_number(value), format_number(*setting.minimum),
                format_number(*setting.minimum)
            )
        };
      }
      if (setting.maximum && value > *setting.maximum) {
        return Checked{
            Checked::Outcome::Adjusted, *setting.maximum,
            std::format(
                "{} is above the maximum {}; using {}", format_number(value), format_number(*setting.maximum),
                format_number(*setting.maximum)
            )
        };
      }
      return accepted(value);
    }

    Checked check_list(const Setting& setting, StringList items) {
      StringList kept;
      std::string dropped;
      const auto note = [&dropped](std::string text) {
        if (!dropped.empty()) {
          dropped += "; ";
        }
        dropped += std::move(text);
      };

      for (std::string& item : items) {
        const bool allowed = setting.choices.empty()
            || std::ranges::any_of(setting.choices, [&item](const Choice& entry) { return entry.value == item; });
        if (!allowed) {
          note(std::format("\"{}\" is not a valid entry", item));
          continue;
        }
        if (std::ranges::find(kept, item) != kept.end()) {
          note(std::format("\"{}\" is listed twice", item));
          continue;
        }
        kept.push_back(std::move(item));
      }

      if (dropped.empty()) {
        return accepted(std::move(kept));
      }
      return Checked{Checked::Outcome::Adjusted, std::move(kept), dropped + "; ignoring it"};
    }

  } // namespace

  // ---- Public API ------------------------------------------------------------------------------

  std::string to_toml_literal(const Value& value) {
    struct Visitor {
      static std::string quote(const std::string& text) {
        std::string out = "\"";
        for (const char c : text) {
          if (c == '"' || c == '\\') {
            out.push_back('\\');
          }
          out.push_back(c);
        }
        out.push_back('"');
        return out;
      }

      std::string operator()(std::monostate) const { return {}; }
      std::string operator()(bool v) const { return v ? "true" : "false"; }
      std::string operator()(std::int64_t v) const { return std::format("{}", v); }
      std::string operator()(double v) const {
        // TOML floats need a fractional part or an exponent.
        std::string text = std::format("{}", v);
        if (text.find_first_of(".eEn") == std::string::npos) {
          text += ".0";
        }
        return text;
      }
      std::string operator()(const std::string& v) const { return quote(v); }
      std::string operator()(const StringList& v) const {
        std::string out = "[";
        for (std::size_t i = 0; i < v.size(); ++i) {
          out += (i == 0 ? "" : ", ") + quote(v[i]);
        }
        return out + "]";
      }
    };
    return std::visit(Visitor{}, value);
  }

  std::string_view type_name(Type type) {
    switch (type) {
    case Type::Bool:
      return "boolean";
    case Type::Int:
      return "integer";
    case Type::Float:
      return "number";
    case Type::String:
      return "string";
    case Type::Enum:
      return "choice";
    case Type::Color:
      return "colour";
    case Type::ColorSpec:
      return "colour or role";
    case Type::Time:
      return "time";
    case Type::TimeZone:
      return "time zone";
    case Type::List:
      return "list";
    }
    return "value";
  }

  std::string_view page_title(Page page) {
    switch (page) {
    case Page::Appearance:
      return "Appearance";
    case Page::Bar:
      return "Bar";
    case Page::Wallpaper:
      return "Wallpaper";
    case Page::Launcher:
      return "Launcher";
    case Page::LockScreen:
      return "Lock Screen";
    case Page::Notifications:
      return "Notifications";
    case Page::Osd:
      return "OSD";
    case Page::Sounds:
      return "Sounds";
    case Page::Power:
      return "Power";
    case Page::NightLight:
      return "Night Light";
    }
    return "";
  }

  std::string_view control_name(Control control) {
    switch (control) {
    case Control::Switch:
      return "Switch";
    case Control::Stepper:
      return "Stepper";
    case Control::Slider:
      return "Slider";
    case Control::Segmented:
      return "Segmented";
    case Control::Dropdown:
      return "Dropdown";
    case Control::ColorDropdown:
      return "Colour dropdown";
    case Control::FontDropdown:
      return "Font dropdown";
    case Control::TextField:
      return "Text field";
    case Control::TimeField:
      return "Time field";
    case Control::ColorButton:
      return "Colour button";
    case Control::Chips:
      return "Chips";
    case Control::FolderField:
      return "Folder field";
    case Control::FileField:
      return "File field";
    case Control::SoundField:
      return "Sound field";
    case Control::Custom:
      return "Custom editor";
    }
    return "";
  }

  std::string Setting::location() const {
    std::string out{page_title(page)};
    if (!subpage.empty()) {
      // Widget sub-pages hang off the widget editor (SET-34).
      out += " › Widgets › " + subpage;
    }
    return out;
  }

  Checked check_value(const Setting& setting, Value candidate) {
    if (std::holds_alternative<std::monostate>(candidate)) {
      if (setting.optional) {
        return accepted(std::monostate{});
      }
      return rejected(setting, "a value is required");
    }

    const auto mismatch = [&]() {
      return rejected(setting, std::format("expected {}, got {}", expected_kind(setting.type), value_kind(candidate)));
    };

    switch (setting.type) {
    case Type::Bool:
      if (!std::holds_alternative<bool>(candidate)) {
        return mismatch();
      }
      return accepted(std::move(candidate));

    case Type::Int:
      if (!std::holds_alternative<std::int64_t>(candidate)) {
        return mismatch();
      }
      return check_integer(setting, std::get<std::int64_t>(candidate));

    case Type::Float:
      // TOML writers drop the fraction of whole numbers, so 1 is as good as 1.0 here.
      if (std::holds_alternative<std::int64_t>(candidate)) {
        return check_number(setting, static_cast<double>(std::get<std::int64_t>(candidate)));
      }
      if (!std::holds_alternative<double>(candidate)) {
        return mismatch();
      }
      return check_number(setting, std::get<double>(candidate));

    case Type::String:
      if (!std::holds_alternative<std::string>(candidate)) {
        return mismatch();
      }
      return accepted(std::move(candidate));

    case Type::Enum: {
      if (!std::holds_alternative<std::string>(candidate)) {
        return mismatch();
      }
      const std::string& text = std::get<std::string>(candidate);
      const bool known =
          std::ranges::any_of(setting.choices, [&text](const Choice& entry) { return entry.value == text; });
      if (!known) {
        return rejected(setting, std::format("\"{}\" is not one of {}", text, join_choices(setting)));
      }
      return accepted(std::move(candidate));
    }

    case Type::Color: {
      if (!std::holds_alternative<std::string>(candidate)) {
        return mismatch();
      }
      const std::string& text = std::get<std::string>(candidate);
      if (!parse_hex_color(text)) {
        return rejected(setting, std::format("\"{}\" is not a colour such as \"#0B0B0E\"", text));
      }
      return accepted(std::move(candidate));
    }

    case Type::ColorSpec: {
      if (!std::holds_alternative<std::string>(candidate)) {
        return mismatch();
      }
      const std::string& text = std::get<std::string>(candidate);
      const bool role =
          std::ranges::any_of(setting.choices, [&text](const Choice& entry) { return entry.value == text; });
      if (!role && !parse_hex_color(text)) {
        return rejected(
            setting, std::format("\"{}\" is neither a palette role nor a colour such as \"#0B0B0E\"", text)
        );
      }
      return accepted(std::move(candidate));
    }

    case Type::Time: {
      if (!std::holds_alternative<std::string>(candidate)) {
        return mismatch();
      }
      const std::string& text = std::get<std::string>(candidate);
      if (!is_time_of_day(text)) {
        return rejected(setting, std::format("\"{}\" is not a time such as \"07:30\"", text));
      }
      return accepted(std::move(candidate));
    }

    case Type::TimeZone: {
      if (!std::holds_alternative<std::string>(candidate)) {
        return mismatch();
      }
      const std::string& text = std::get<std::string>(candidate);
      if (!is_known_time_zone(text)) {
        return rejected(setting, std::format("\"{}\" is not a time zone this system knows", text));
      }
      return accepted(std::move(candidate));
    }

    case Type::List:
      if (!std::holds_alternative<StringList>(candidate)) {
        return mismatch();
      }
      return check_list(setting, std::move(std::get<StringList>(candidate)));
    }

    return rejected(setting, "the value could not be checked");
  }

  std::optional<Value> value_from_literal(const Setting& setting, std::string_view text) {
    switch (setting.type) {
    case Type::Bool:
      if (text == "true" || text == "false") {
        return Value{text == "true"};
      }
      return std::nullopt;
    case Type::Int: {
      std::int64_t number = 0;
      const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
      if (error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
      }
      return Value{number};
    }
    case Type::Float: {
      double number = 0.0;
      const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
      if (error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
      }
      return Value{number};
    }
    case Type::String:
    case Type::Enum:
    case Type::Color:
    case Type::ColorSpec:
    case Type::Time:
    case Type::TimeZone:
      return Value{std::string{text}};
    case Type::List:
      return std::nullopt;
    }
    return std::nullopt;
  }

  std::string_view lane_key(Lane lane) {
    switch (lane) {
    case Lane::Start:
      return "bar.start";
    case Lane::Center:
      return "bar.center";
    case Lane::End:
      return "bar.end";
    }
    return "";
  }

  std::string_view lane_title(Lane lane) {
    switch (lane) {
    case Lane::Start:
      return "Start";
    case Lane::Center:
      return "Center";
    case Lane::End:
      return "End";
    }
    return "";
  }

  const WidgetInfo* find_widget(std::string_view id) {
    for (const WidgetInfo& widget : kWidgets) {
      if (widget.id == id) {
        return &widget;
      }
    }
    return nullptr;
  }

  Schema::Schema() {
    add_appearance(settings_);
    add_bar(settings_);
    add_widget_visibility(settings_);
    add_widgets(settings_);
    add_wallpaper(settings_);
    add_notifications(settings_);
    add_osd(settings_);
    add_launcher(settings_);
    add_lockscreen(settings_);
    add_night_light(settings_);
    add_location(settings_);
    add_power(settings_);
    add_sounds(settings_);
    for (std::size_t i = 0; i < settings_.size(); ++i) {
      Setting& setting = settings_[i];
      setting.milestone = milestone_of(setting);
      if (!setting.is_field()) {
        continue;
      }
      // "notification.filter.<name>.match" belongs to the family "notification.filter".
      const std::size_t at = setting.key.find(kMemberPlaceholder);
      const std::string family = setting.key.substr(0, at - 1);
      auto found = std::ranges::find(families_, family, &Family::key);
      if (found == families_.end()) {
        families_.push_back(Family{family, {}});
        found = families_.end() - 1;
      }
      found->fields.push_back(i);
    }
  }

  const Schema& Schema::instance() {
    static const Schema schema;
    return schema;
  }

  std::optional<std::size_t> Schema::index_of(std::string_view key) const {
    for (std::size_t i = 0; i < settings_.size(); ++i) {
      if (settings_[i].key == key) {
        return i;
      }
    }
    return std::nullopt;
  }

  const Setting* Schema::find(std::string_view key) const {
    const std::optional<std::size_t> index = index_of(key);
    return index ? &settings_[*index] : nullptr;
  }

  bool Setting::is_field() const { return key.find(kMemberPlaceholder) != std::string::npos; }

  std::string_view MemberKey::field() const {
    if (setting == nullptr) {
      return {};
    }
    const std::string_view key = setting->key;
    return key.substr(key.rfind('.') + 1);
  }

  bool is_member_name(std::string_view name) {
    if (name.empty()) {
      return false;
    }
    return std::ranges::all_of(name, [](char c) {
      return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    });
  }

  const Family* Schema::find_family(std::string_view key) const {
    const auto found = std::ranges::find(families_, key, &Family::key);
    return found == families_.end() ? nullptr : &*found;
  }

  std::optional<MemberKey> Schema::find_member(std::string_view key) const {
    for (const Family& family : families_) {
      if (key.size() <= family.key.size() + 1 || !key.starts_with(family.key) || key[family.key.size()] != '.') {
        continue;
      }
      const std::string_view rest = key.substr(family.key.size() + 1);
      const std::size_t dot = rest.find('.');
      const std::string_view name = rest.substr(0, dot);
      if (!is_member_name(name)) {
        return std::nullopt;
      }
      if (dot == std::string_view::npos) {
        return MemberKey{&family, std::string{name}, nullptr};
      }
      const std::string_view field = rest.substr(dot + 1);
      for (const std::size_t index : family.fields) {
        const Setting& setting = settings_[index];
        if (std::string_view{setting.key}.substr(setting.key.rfind('.') + 1) == field) {
          return MemberKey{&family, std::string{name}, &setting};
        }
      }
      return std::nullopt;
    }
    return std::nullopt;
  }

  bool Schema::is_table(std::string_view path) const {
    return std::ranges::any_of(settings_, [path](const Setting& setting) {
      return setting.key.size() > path.size() && setting.key.starts_with(path) && setting.key[path.size()] == '.';
    });
  }

} // namespace shelly::config
