#include "core/config/docgen.hpp"
#include "core/config/schema.hpp"
#include "core/config/snapshot.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <set>
#include <string>

using namespace shelly::config;

namespace {

  const Setting& setting(std::string_view key) {
    const Setting* found = Schema::instance().find(key);
    REQUIRE(found != nullptr);
    return *found;
  }

  Checked check(std::string_view key, Value value) { return check_value(setting(key), std::move(value)); }

  using Outcome = Checked::Outcome;

} // namespace

// ---- The table itself ---------------------------------------------------------------------------

TEST_CASE("every key is declared exactly once", "[schema]") {
  std::set<std::string> seen;
  for (const Setting& entry : Schema::instance().settings()) {
    INFO(entry.key);
    CHECK(seen.insert(entry.key).second);
  }
}

TEST_CASE("every setting is complete enough to build a row and a search entry", "[schema]") {
  // CFG-02, SET-21: label, description, page and group for every setting.
  for (const Setting& entry : Schema::instance().settings()) {
    INFO(entry.key);
    CHECK_FALSE(entry.label.empty());
    CHECK_FALSE(entry.description.empty());
    CHECK_FALSE(entry.group.empty());
    CHECK_FALSE(entry.requirement.empty());
    CHECK(entry.key.find('.') != std::string::npos); // Every setting lives in a table.
    CHECK(entry.description.back() == '.');
  }
}

TEST_CASE("every default passes its own validation", "[schema]") {
  for (const Setting& entry : Schema::instance().settings()) {
    INFO(entry.key);
    const Checked checked = check_value(entry, entry.fallback);
    CHECK(checked.outcome == Outcome::Ok);
    CHECK(checked.value == entry.fallback);
  }
}

TEST_CASE("conditions refer to real settings and real values", "[schema]") {
  // SET-11: "shown only when" and "disabled because" depend on other settings.
  for (const Setting& entry : Schema::instance().settings()) {
    for (const std::optional<Condition>* condition : {&entry.visible_when, &entry.enabled_when}) {
      if (!condition->has_value()) {
        continue;
      }
      INFO(entry.key << " depends on " << (*condition)->key);
      const Setting* other = Schema::instance().find((*condition)->key);
      REQUIRE(other != nullptr);
      REQUIRE_FALSE((*condition)->values.empty());
      for (const std::string& value : (*condition)->values) {
        INFO(value);
        if (other->type == Type::Enum) {
          CHECK(std::ranges::any_of(other->choices, [&](const Choice& choice) { return choice.value == value; }));
        } else {
          REQUIRE(other->type == Type::Bool);
          CHECK((value == "true" || value == "false"));
        }
      }
    }
    // A row disabled by a condition must say why (SET-11).
    if (entry.enabled_when) {
      INFO(entry.key);
      CHECK_FALSE(entry.enabled_when->reason.empty());
    }
  }
}

TEST_CASE("a forced value fits its setting", "[schema]") {
  // WS-13: Minimal style shows Show labels as on while it is disabled.
  for (const Setting& entry : Schema::instance().settings()) {
    if (entry.enabled_when && !entry.enabled_when->forced.empty()) {
      INFO(entry.key);
      const std::optional<Value> forced = value_from_literal(entry, entry.enabled_when->forced);
      REQUIRE(forced.has_value());
      CHECK(check_value(entry, *forced).outcome == Outcome::Ok);
    }
  }
  const Setting& labels = setting("widget.workspaces.show_labels");
  REQUIRE(labels.enabled_when.has_value());
  CHECK(labels.enabled_when->forced == "true");
}

TEST_CASE("literals parse for each type", "[schema]") {
  CHECK(value_from_literal(setting("bar.thickness"), "40") == Value{std::int64_t{40}});
  CHECK_FALSE(value_from_literal(setting("bar.thickness"), "forty").has_value());
  CHECK(value_from_literal(setting("widget.workspaces.show_labels"), "false") == Value{false});
  CHECK_FALSE(value_from_literal(setting("widget.workspaces.show_labels"), "no").has_value());
  CHECK(value_from_literal(setting("bar.position"), "left") == Value{std::string{"left"}});
  CHECK(value_from_literal(setting("bar.background_opacity"), "0.5") == Value{0.5});
}

TEST_CASE("every setting and widget names the milestone that builds it", "[schema]") {
  // Settings shows a setting only once its feature exists (kBuiltMilestone).
  for (const Setting& entry : Schema::instance().settings()) {
    INFO(entry.key);
    CHECK(entry.milestone >= 1);
    CHECK(entry.milestone <= 9);
  }
  for (const WidgetInfo& widget : kWidgets) {
    INFO(widget.id);
    CHECK(widget.milestone >= 1);
    CHECK(widget.milestone <= 9);
  }

  // Everything is built since M9.
  CHECK(setting("appearance.font_family").is_built());
  CHECK(setting("bar.thickness").is_built());
  CHECK(setting("widget.clock.format").is_built());
  CHECK(setting("widget.workspaces.style").is_built());
  CHECK(setting("widget.active_window.display").is_built());
  CHECK(setting("widget.network.visible").is_built());    // The eye exists for every widget (SET-33).
  CHECK(setting("bar.autohide").is_built());              // On and Smart came with M9.
  CHECK(setting("widget.network.show_label").is_built()); // M3
  CHECK(setting("widget.bluetooth.connect_when_enabled").is_built());
  CHECK(setting("location.latitude").is_built());                         // The Weather widget's place (WX-04).
  CHECK(setting("widget.bluetooth.connection_notifications").is_built()); // Toasts exist since M5.
  CHECK(setting("location.custom_schedule").is_built());                  // Night light (M8).
  CHECK(setting("power.battery.suspend_after").is_built());
  CHECK(find_widget("clock")->is_built());
  CHECK(find_widget("battery")->is_built());
  // M4: the panels, their widgets and the calendar's keys.
  CHECK(find_widget("session")->is_built());
  CHECK(find_widget("launcher")->is_built());
  CHECK(find_widget("clipboard")->is_built());
  CHECK(setting("launcher.display").is_built());
  CHECK(setting("widget.clipboard.history_max_entries").is_built());
  CHECK(setting("widget.clock.show_week_numbers").is_built());
  // M5: notifications, the OSD and their pages; night light's kind came with M8.
  CHECK(find_widget("notifications")->is_built());
  CHECK(setting("notification.position").is_built());
  CHECK(setting("notification.filter.<name>.match").is_built());
  CHECK(setting("osd.kinds.lock_keys").is_built());
  CHECK(setting("osd.kinds.nightlight").is_built());
  // M6: the wallpaper, its widget, the backdrop and the per-monitor folders.
  CHECK(find_widget("wallpaper")->is_built());
  CHECK(setting("wallpaper.transition").is_built());
  CHECK(setting("wallpaper.automation.interval_seconds").is_built());
  CHECK(setting("wallpaper.monitor.<name>.directory").is_built());
  CHECK(setting("backdrop.blur_intensity").is_built());
  // M7: the lock screen and its page.
  CHECK(setting("lockscreen.enabled").is_built());
  CHECK(setting("lockscreen.transition").is_built());
  CHECK(setting("lockscreen.monitors").is_built());
  // M8: power, night light and their pages; auto-hide's On and Smart wait for M9.
  CHECK(setting("power.plugged_in.screen_off_after").is_built());
  CHECK(setting("nightlight.temperature_night").is_built());
  CHECK(setting("location.sunrise").is_built());
}

TEST_CASE("night light keeps the reference's keys and defaults", "[schema]") {
  // NL-01 to NL-06; docs/parity/nightlight.md, "Settings".
  const Snapshot defaults;
  CHECK_FALSE(defaults.get_bool("nightlight.enabled"));
  CHECK_FALSE(defaults.get_bool("nightlight.force"));
  CHECK(defaults.get_int("nightlight.temperature_day") == 6500);
  CHECK(defaults.get_int("nightlight.temperature_night") == 4000);
  CHECK(setting("nightlight.temperature_day").minimum == 1000.0);
  CHECK(setting("nightlight.temperature_day").maximum == 10000.0);
  CHECK(setting("nightlight.temperature_night").page == Page::NightLight);
  CHECK_FALSE(defaults.get_bool("location.custom_schedule"));
  CHECK(defaults.get_string("location.sunset") == "20:30");
  CHECK(defaults.get_string("location.sunrise") == "07:30");
  // PWR-01 to PWR-04: the defaults of Appendix A, Never as 0.
  CHECK(defaults.get_int("power.battery.screen_off_after") == 300);
  CHECK(defaults.get_int("power.battery.suspend_after") == 900);
  CHECK(defaults.get_int("power.plugged_in.screen_off_after") == 600);
  CHECK(defaults.get_int("power.plugged_in.suspend_after") == 0);
  // PWR-05 to PWR-08: nothing follows the power source until the owner says so.
  CHECK(defaults.get_int("power.battery.refresh_rate") == 0);
  CHECK(defaults.get_string("power.battery.power_profile") == "unchanged");
  CHECK(defaults.get_int("power.plugged_in.refresh_rate") == 0);
  CHECK(defaults.get_string("power.plugged_in.power_profile") == "unchanged");
}

TEST_CASE("the lock screen keeps the reference's keys and defaults", "[schema]") {
  // LOCK-07; docs/parity/lockscreen.md, "Settings".
  const Snapshot defaults;
  CHECK(defaults.get_bool("lockscreen.enabled"));
  CHECK(defaults.get_bool("lockscreen.lock_before_suspend"));
  CHECK_FALSE(defaults.get_bool("lockscreen.dnd"));
  CHECK(defaults.get_int("lockscreen.grace_period_seconds") == 0);
  CHECK(setting("lockscreen.grace_period_seconds").maximum == 60.0);
  CHECK(defaults.get_bool("lockscreen.fingerprint"));
  CHECK_FALSE(defaults.get_bool("lockscreen.allow_empty_password"));
  CHECK_FALSE(defaults.get_bool("lockscreen.blurred_desktop"));
  CHECK(defaults.get_list("lockscreen.transition").size() == 12);
  CHECK(defaults.get_number("lockscreen.transition_duration") == 1500.0);
  CHECK(setting("lockscreen.transition_duration").minimum == 100.0);
  CHECK(setting("lockscreen.transition_duration").maximum == 30000.0);
  CHECK(defaults.get_number("lockscreen.edge_smoothness") == 0.3);
  CHECK(defaults.get_number("lockscreen.blur_intensity") == 0.5);
  CHECK(defaults.get_number("lockscreen.tint_intensity") == 0.3);
  CHECK(defaults.get_string("lockscreen.tint_color") == "surface");
  CHECK(defaults.get_string("lockscreen.wallpaper").empty());
  CHECK(defaults.get_list("lockscreen.monitors").empty());
  // Every row but the switch waits for the lock screen to be on.
  CHECK_FALSE(setting("lockscreen.enabled").enabled_when.has_value());
  CHECK(setting("lockscreen.dnd").enabled_when.has_value());
  CHECK(setting("lockscreen.wallpaper").control == Control::FileField);
}

TEST_CASE("choices are distinct and labelled", "[schema]") {
  for (const Setting& entry : Schema::instance().settings()) {
    INFO(entry.key);
    std::set<std::string> values;
    for (const Choice& choice : entry.choices) {
      CHECK(values.insert(choice.value).second);
      CHECK_FALSE(choice.label.empty());
    }
    std::set<std::int64_t> numbers;
    for (const IntChoice& choice : entry.int_choices) {
      CHECK(numbers.insert(choice.value).second);
      CHECK_FALSE(choice.label.empty());
    }
    if (entry.type == Type::Enum) {
      CHECK_FALSE(entry.choices.empty());
    }
  }
}

TEST_CASE("tables and settings are told apart", "[schema]") {
  const Schema& schema = Schema::instance();
  CHECK(schema.is_table("bar"));
  CHECK(schema.is_table("widget"));
  CHECK(schema.is_table("widget.clock"));
  CHECK(schema.is_table("power.battery"));
  CHECK_FALSE(schema.is_table("bar.thickness"));
  CHECK_FALSE(schema.is_table("ba"));
  CHECK_FALSE(schema.is_table("nonsense"));

  CHECK(schema.find("bar.thickness") != nullptr);
  CHECK(schema.find("bar") == nullptr);
  CHECK(schema.find("bar.thicknes") == nullptr);
  CHECK(schema.index_of("bar.thickness").has_value());
}

// ---- Appendix A ---------------------------------------------------------------------------------

TEST_CASE("the defaults are those of Appendix A", "[schema]") {
  const Snapshot defaults;

  CHECK(defaults.get_string("appearance.font_family").empty());
  CHECK(defaults.get_int("appearance.system_font_size") == 0);

  CHECK(defaults.get_int("bar.thickness") == 34);
  CHECK(defaults.get_string("bar.position") == "top");
  CHECK(defaults.get_number("bar.background_opacity") == 1.0);
  CHECK(defaults.get_string("bar.color") == "#0B0B0E");
  CHECK(defaults.get_int("bar.font_size") == 13);
  CHECK(defaults.get_int("bar.font_weight") == 500);
  CHECK(defaults.get_string("bar.autohide") == "off");

  CHECK(defaults.get_string("widget.launcher.display") == "icon");
  CHECK(defaults.get_string("widget.launcher.icon").empty());
  CHECK(defaults.get_string("widget.launcher.text") == "Apps");
  CHECK_FALSE(defaults.get_bool("widget.launcher.bold"));
  CHECK_FALSE(defaults.get_bool("widget.wallpaper.open_near_widget"));
  CHECK(defaults.get_string("widget.active_window.display") == "both");
  CHECK(defaults.get_string("widget.active_window.text") == "title"); // AW-08
  CHECK(defaults.get_string("widget.active_window.empty_text").empty());
  CHECK(defaults.get_string("widget.weather.unit") == "celsius");

  CHECK(defaults.get_string("widget.workspaces.type") == "fixed");
  CHECK(defaults.get_int("widget.workspaces.count") == 6);
  CHECK(defaults.get_bool("widget.workspaces.show_labels"));
  CHECK_FALSE(defaults.get_bool("widget.workspaces.scroll_wrap"));
  CHECK(defaults.get_string("widget.workspaces.style") == "minimal");
  CHECK(defaults.get_string("widget.workspaces.focused_color") == "primary");
  CHECK(defaults.get_string("widget.workspaces.occupied_color") == "secondary");
  CHECK(defaults.get_string("widget.workspaces.empty_color") == "secondary");
  CHECK(defaults.get_string("widget.workspaces.urgent_color") == "error");

  CHECK(defaults.get_bool("widget.cpu.show_percentage"));
  CHECK(defaults.get_bool("widget.ram.show_percentage"));
  CHECK(defaults.get_bool("widget.gpu.show_percentage"));
  CHECK(defaults.get_bool("widget.disk.show_percentage"));
  // CPU-02, RAM-02, GPU-02, DISK-02: each starts with the value it always had, Disk as RAM.
  CHECK(defaults.get_string("widget.cpu.value") == "usage");
  CHECK(defaults.get_string("widget.ram.value") == "percentage");
  CHECK(defaults.get_string("widget.gpu.value") == "usage");
  CHECK(defaults.get_string("widget.disk.value") == "percentage");
  CHECK(defaults.get_string("widget.gpu.device") == "discrete"); // GPU-03
  CHECK_FALSE(defaults.get_bool("widget.network.show_label"));
  CHECK(defaults.get_bool("widget.battery.show_percentage"));
  CHECK_FALSE(defaults.get_bool("widget.audio.show_percentage"));
  CHECK(defaults.get_int("widget.clock.font_weight") == 0);

  CHECK(defaults.get_list("widget.session.actions") == StringList{"lock", "logout", "suspend", "reboot", "shutdown"});
  CHECK(defaults.get_list("widget.session.hidden_actions").empty());
  CHECK(defaults.get_string("widget.session.display") == "grid");
  CHECK(defaults.get_string("widget.session.grid_rows") == "single");
  CHECK_FALSE(defaults.get_bool("widget.session.open_near_widget"));

  CHECK(defaults.get_string("launcher.display") == "list");
  CHECK_FALSE(defaults.get_bool("launcher.recent_first"));

  CHECK(defaults.get_string("location.name").empty());
  CHECK_FALSE(defaults.is_set("location.latitude"));
  CHECK_FALSE(defaults.is_set("location.longitude"));
  CHECK_FALSE(defaults.get_bool("location.custom_schedule"));
  CHECK(defaults.get_string("location.sunset") == "20:30");
  CHECK(defaults.get_string("location.sunrise") == "07:30");

  CHECK(defaults.get_int("power.battery.screen_off_after") == 300);
  CHECK(defaults.get_int("power.battery.suspend_after") == 900);
  CHECK(defaults.get_int("power.plugged_in.screen_off_after") == 600);
  CHECK(defaults.get_int("power.plugged_in.suspend_after") == 0);
  // PWR-05 to PWR-08: nothing follows the power source until the owner says so.
  CHECK(defaults.get_int("power.battery.refresh_rate") == 0);
  CHECK(defaults.get_string("power.battery.power_profile") == "unchanged");
  CHECK(defaults.get_int("power.plugged_in.refresh_rate") == 0);
  CHECK(defaults.get_string("power.plugged_in.power_profile") == "unchanged");

  // SND-01 to SND-05: the owner's three sounds; startup and shutdown are silent.
  CHECK(defaults.get_string("sounds.startup").empty());
  CHECK(defaults.get_string("sounds.shutdown").empty());
  CHECK(defaults.get_string("sounds.usb_insert") == "usb_insert.wav");
  CHECK(defaults.get_string("sounds.usb_remove") == "usb_remove.wav");
  CHECK(defaults.get_string("sounds.notification") == "notification.wav");
}

TEST_CASE("the five sounds are one group on their own page", "[schema]") {
  // SND-01 to SND-05, SND-10
  int count = 0;
  for (const Setting& entry : Schema::instance().settings()) {
    if (!entry.key.starts_with("sounds.")) {
      continue;
    }
    ++count;
    INFO(entry.key);
    CHECK(entry.page == Page::Sounds);
    CHECK(entry.group == "Events");
    CHECK(entry.type == Type::String);
    CHECK(entry.control == Control::SoundField);
    CHECK(entry.is_built());
  }
  CHECK(count == 5);
  CHECK(setting("sounds.notification").location() == "Sounds");
}

TEST_CASE("the default bar layout is Appendix B", "[schema]") {
  const Snapshot defaults;
  CHECK(defaults.get_list("bar.start") == StringList{"launcher", "workspaces", "active_window"});
  CHECK(defaults.get_list("bar.center") == StringList{"clock"});
  CHECK(
      defaults.get_list("bar.end")
      == StringList{
          "weather", "cpu", "ram", "gpu", "disk", "wallpaper", "clipboard", "network", "bluetooth", "audio", "battery",
          "notifications", "session"
      }
  );

  // Weather, CPU, RAM, GPU and Disk start hidden; everything else is shown.
  for (const WidgetInfo& widget : kWidgets) {
    INFO(widget.id);
    const bool hidden =
        widget.id == "weather" || widget.id == "cpu" || widget.id == "ram" || widget.id == "gpu" || widget.id == "disk";
    CHECK(defaults.get_bool("widget." + std::string{widget.id} + ".visible") == !hidden);
  }
}

TEST_CASE("there are exactly seventeen widgets", "[schema]") {
  // WGT-01.
  CHECK(kWidgets.size() == 17);
  std::set<std::string_view> ids;
  for (const WidgetInfo& widget : kWidgets) {
    INFO(widget.id);
    CHECK(ids.insert(widget.id).second);
    CHECK(find_widget(widget.id) == &widget);
    CHECK(Schema::instance().find("widget." + std::string{widget.id} + ".visible") != nullptr);
  }
  CHECK(find_widget("tray") == nullptr); // A non-goal (1.3).
}

TEST_CASE("the CPU, RAM, GPU and Disk widgets each have two values", "[schema]") {
  // SYS-03: a switch and the choice a click on the widget flips, on the widget's sub-page.
  struct Expected {
    const char* id;
    const char* subpage;
    const char* first;
    const char* second;
  };
  for (const Expected& expected : {
           Expected{"cpu", "CPU", "usage", "temperature"},
           Expected{"ram", "RAM", "percentage", "used"},
           Expected{"gpu", "GPU", "usage", "temperature"},
           Expected{"disk", "Disk", "percentage", "used"},
       }) {
    INFO(expected.id);
    const Setting& shown = setting("widget." + std::string{expected.id} + ".show_percentage");
    CHECK(shown.label == "Show value");
    CHECK(shown.subpage == expected.subpage);
    CHECK(shown.control == Control::Switch);

    const Setting& value = setting("widget." + std::string{expected.id} + ".value");
    CHECK(value.label == "Value");
    CHECK(value.subpage == expected.subpage);
    CHECK(value.control == Control::Segmented);
    REQUIRE(value.choices.size() == 2);
    CHECK(value.choices[0].value == expected.first);
    CHECK(value.choices[1].value == expected.second);
    // Nothing to choose while the value is hidden.
    REQUIRE(value.visible_when);
    CHECK(value.visible_when->key == shown.key);
    CHECK(value.is_built());
    CHECK(check_value(value, std::string{"both"}).outcome == Checked::Outcome::Rejected);
  }

  // GPU-03
  const Setting& device = setting("widget.gpu.device");
  CHECK(device.label == "Graphics card");
  CHECK(device.subpage == "GPU");
  REQUIRE(device.choices.size() == 2);
  CHECK(device.choices[0].value == "discrete");
  CHECK(device.choices[1].value == "integrated");

  // Battery and Audio have a percentage and nothing else.
  CHECK(setting("widget.battery.show_percentage").label == "Show percentage");
  CHECK(Schema::instance().find("widget.battery.value") == nullptr);

  const WidgetInfo* gpu = find_widget("gpu");
  REQUIRE(gpu != nullptr);
  CHECK(gpu->name == "GPU");
  CHECK(gpu->is_built());
  CHECK(gpu->added_later); // D291

  // DISK-01, DISK-02: the root partition and nothing to choose about it.
  const WidgetInfo* disk = find_widget("disk");
  REQUIRE(disk != nullptr);
  CHECK(disk->name == "Disk");
  CHECK(disk->is_built());
  CHECK(disk->added_later);
  CHECK(Schema::instance().find("widget.disk.path") == nullptr);
  CHECK(Schema::instance().find("widget.disk.device") == nullptr);
}

TEST_CASE("the defaults already satisfy the cross-key rules", "[schema]") {
  Snapshot snapshot;
  std::vector<Problem> problems;
  normalize(snapshot, &problems);
  CHECK(problems.empty());
  CHECK(snapshot == Snapshot{});
}

// ---- check_value --------------------------------------------------------------------------------

TEST_CASE("integers are clamped to their range", "[schema][validation]") {
  // CFG-03, BAR-01: 24 to 64.
  CHECK(check("bar.thickness", std::int64_t{34}).outcome == Outcome::Ok);
  CHECK(check("bar.thickness", std::int64_t{24}).outcome == Outcome::Ok);
  CHECK(check("bar.thickness", std::int64_t{64}).outcome == Outcome::Ok);

  const Checked high = check("bar.thickness", std::int64_t{100});
  CHECK(high.outcome == Outcome::Adjusted);
  CHECK(high.value == Value{std::int64_t{64}});
  CHECK(high.message == "100 is above the maximum 64; using 64");

  const Checked low = check("bar.thickness", std::int64_t{-5});
  CHECK(low.outcome == Outcome::Adjusted);
  CHECK(low.value == Value{std::int64_t{24}});
  CHECK(low.message == "-5 is below the minimum 24; using 24");
}

TEST_CASE("zero means 'leave as it is' for the system font size", "[schema][validation]") {
  // APP-02: 8 to 20 pt, or 0.
  CHECK(check("appearance.system_font_size", std::int64_t{0}).outcome == Outcome::Ok);
  CHECK(check("appearance.system_font_size", std::int64_t{11}).outcome == Outcome::Ok);
  CHECK(check("appearance.system_font_size", std::int64_t{3}).value == Value{std::int64_t{8}});
  CHECK(check("appearance.system_font_size", std::int64_t{40}).value == Value{std::int64_t{20}});
}

TEST_CASE("a power source's refresh rate and profile are checked for form only", "[schema][validation]") {
  // PWR-05, PWR-07: which rates there are depends on the panel, so the file takes any
  // whole number of hertz, and 0 to leave the rate as it is.
  for (const char* key : {"power.battery.refresh_rate", "power.plugged_in.refresh_rate"}) {
    CHECK(check(key, std::int64_t{0}).outcome == Outcome::Ok);
    CHECK(check(key, std::int64_t{60}).outcome == Outcome::Ok);
    CHECK(check(key, std::int64_t{144}).outcome == Outcome::Ok);
    CHECK(check(key, std::int64_t{-60}).value == Value{std::int64_t{1}});
    CHECK(check(key, 59.94).outcome == Outcome::Rejected);
  }
  // PWR-06, PWR-08: power-profiles-daemon's names, or "unchanged".
  for (const char* key : {"power.battery.power_profile", "power.plugged_in.power_profile"}) {
    for (const char* profile : {"unchanged", "power-saver", "balanced", "performance"}) {
      CHECK(check(key, std::string{profile}).outcome == Outcome::Ok);
    }
    CHECK(check(key, std::string{"turbo"}).outcome == Outcome::Rejected);
    CHECK(check(key, std::string{}).outcome == Outcome::Rejected);
  }
}

TEST_CASE("an integer restricted to a list takes only those values", "[schema][validation]") {
  // BAR-06.
  for (const std::int64_t weight : {400, 500, 600, 700}) {
    CHECK(check("bar.font_weight", weight).outcome == Outcome::Ok);
  }
  const Checked odd = check("bar.font_weight", std::int64_t{450});
  CHECK(odd.outcome == Outcome::Rejected);
  CHECK(odd.value == Value{std::int64_t{500}});
  CHECK(odd.message == "450 is not one of 400, 500, 600, 700; using the default 500");

  // CLK-02 adds 0 for "inherit from bar".
  CHECK(check("widget.clock.font_weight", std::int64_t{0}).outcome == Outcome::Ok);
  CHECK(check("bar.font_weight", std::int64_t{0}).outcome == Outcome::Rejected);

  // PWR-01: the timeout list, in seconds.
  CHECK(check("power.battery.screen_off_after", std::int64_t{0}).outcome == Outcome::Ok);
  CHECK(check("power.battery.screen_off_after", std::int64_t{7200}).outcome == Outcome::Ok);
  CHECK(check("power.battery.screen_off_after", std::int64_t{240}).outcome == Outcome::Rejected);
}

TEST_CASE("numbers are clamped and accept whole numbers", "[schema][validation]") {
  // BAR-03.
  CHECK(check("bar.background_opacity", 0.5).outcome == Outcome::Ok);
  CHECK(check("bar.background_opacity", std::int64_t{1}).value == Value{1.0});
  CHECK(check("bar.background_opacity", std::int64_t{0}).value == Value{0.0});

  const Checked high = check("bar.background_opacity", 1.5);
  CHECK(high.outcome == Outcome::Adjusted);
  CHECK(high.value == Value{1.0});
  CHECK(high.message == "1.5 is above the maximum 1; using 1");

  CHECK(check("bar.background_opacity", -0.25).value == Value{0.0});
  CHECK(check("bar.background_opacity", std::nan("")).outcome == Outcome::Rejected);
}

TEST_CASE("a wrong type falls back to the default and says so", "[schema][validation]") {
  const Checked text_for_number = check("bar.thickness", std::string{"tall"});
  CHECK(text_for_number.outcome == Outcome::Rejected);
  CHECK(text_for_number.value == Value{std::int64_t{34}});
  CHECK(text_for_number.message == "expected an integer, got a string; using the default 34");

  CHECK(check("bar.thickness", 34.0).outcome == Outcome::Rejected); // A fraction is not a pixel count.
  CHECK(check("widget.launcher.bold", std::string{"yes"}).outcome == Outcome::Rejected);
  CHECK(check("widget.launcher.bold", std::int64_t{1}).outcome == Outcome::Rejected);
  CHECK(check("widget.launcher.text", true).outcome == Outcome::Rejected);
  CHECK(check("bar.start", std::string{"launcher"}).outcome == Outcome::Rejected);
  CHECK(check("bar.position", StringList{"top"}).outcome == Outcome::Rejected);
}

TEST_CASE("choices take only their listed values", "[schema][validation]") {
  // BAR-02.
  for (const char* position : {"top", "bottom", "left", "right"}) {
    CHECK(check("bar.position", std::string{position}).outcome == Outcome::Ok);
  }
  const Checked wrong = check("bar.position", std::string{"middle"});
  CHECK(wrong.outcome == Outcome::Rejected);
  CHECK(wrong.value == Value{std::string{"top"}});
  CHECK(
      wrong.message == "\"middle\" is not one of \"top\", \"bottom\", \"left\", \"right\"; using the default \"top\""
  );

  CHECK(check("bar.position", std::string{"Top"}).outcome == Outcome::Rejected); // Values are lower case.

  // WS-15: roles and GNOME accents, nothing else.
  CHECK(check("widget.workspaces.focused_color", std::string{"tertiary"}).outcome == Outcome::Ok);
  CHECK(check("widget.workspaces.focused_color", std::string{"gnome:purple"}).outcome == Outcome::Ok);
  CHECK(check("widget.workspaces.focused_color", std::string{"on_primary"}).outcome == Outcome::Rejected);
  CHECK(check("widget.workspaces.focused_color", std::string{"#ff0000"}).outcome == Outcome::Rejected);
}

TEST_CASE("colours and times are checked for form", "[schema][validation]") {
  CHECK(check("bar.color", std::string{"#1A1B26"}).outcome == Outcome::Ok);
  CHECK(check("bar.color", std::string{"#abc"}).outcome == Outcome::Ok);
  CHECK(check("bar.color", std::string{"black"}).outcome == Outcome::Rejected);
  CHECK(check("bar.color", std::string{"#1A1B2680"}).outcome == Outcome::Rejected);
  CHECK(check("bar.color", std::string{"black"}).value == Value{std::string{"#0B0B0E"}});

  for (const char* time : {"00:00", "07:30", "20:30", "23:59"}) {
    INFO(time);
    CHECK(check("location.sunset", std::string{time}).outcome == Outcome::Ok);
  }
  for (const char* time : {"24:00", "12:60", "7:30", "07:3", "0730", "07:30:00", "noon", ""}) {
    INFO(time);
    CHECK(check("location.sunset", std::string{time}).outcome == Outcome::Rejected);
  }
}

TEST_CASE("lists drop what does not belong and keep the rest", "[schema][validation]") {
  const Checked cleaned = check("bar.start", StringList{"launcher", "tray", "clock", "launcher"});
  CHECK(cleaned.outcome == Outcome::Adjusted);
  CHECK(cleaned.value == Value{StringList{"launcher", "clock"}});
  CHECK(cleaned.message.find("\"tray\" is not a valid entry") != std::string::npos);
  CHECK(cleaned.message.find("\"launcher\" is listed twice") != std::string::npos);

  CHECK(check("bar.center", StringList{}).outcome == Outcome::Ok); // A lane may be empty.
  CHECK(check("widget.session.hidden_actions", StringList{"suspend"}).outcome == Outcome::Ok);
  CHECK(check("widget.session.hidden_actions", StringList{"hibernate"}).outcome == Outcome::Adjusted);
}

TEST_CASE("only optional settings may be unset", "[schema][validation]") {
  CHECK(check("location.latitude", std::monostate{}).outcome == Outcome::Ok);
  CHECK(check("location.latitude", 27.7).outcome == Outcome::Ok);
  CHECK(check("location.latitude", 120.0).value == Value{90.0});
  CHECK(check("location.longitude", -200.0).value == Value{-180.0});
  CHECK(check("bar.thickness", std::monostate{}).outcome == Outcome::Rejected);

  // An unusable value for an optional setting leaves it unset rather than inventing one.
  const Checked wrong = check("location.latitude", std::string{"north"});
  CHECK(wrong.outcome == Outcome::Rejected);
  CHECK(std::holds_alternative<std::monostate>(wrong.value));
  CHECK(wrong.message == "expected a number, got a string; leaving it unset");
}

// ---- Presentation -------------------------------------------------------------------------------

TEST_CASE("values print as TOML", "[schema]") {
  CHECK(to_toml_literal(Value{true}) == "true");
  CHECK(to_toml_literal(Value{false}) == "false");
  CHECK(to_toml_literal(Value{std::int64_t{34}}) == "34");
  CHECK(to_toml_literal(Value{1.0}) == "1.0");
  CHECK(to_toml_literal(Value{0.25}) == "0.25");
  CHECK(to_toml_literal(Value{std::string{"top"}}) == "\"top\"");
  CHECK(to_toml_literal(Value{std::string{"say \"hi\" \\ bye"}}) == "\"say \\\"hi\\\" \\\\ bye\"");
  CHECK(to_toml_literal(Value{StringList{"a", "b"}}) == "[\"a\", \"b\"]");
  CHECK(to_toml_literal(Value{StringList{}}) == "[]");
  CHECK(to_toml_literal(Value{std::monostate{}}).empty());
}

TEST_CASE("settings know where they live in the Settings app", "[schema]") {
  // SET-22: search results show the location; SET-34: widget settings are sub-pages.
  CHECK(setting("bar.thickness").location() == "Bar");
  CHECK(setting("appearance.font_family").location() == "Appearance");
  CHECK(setting("widget.workspaces.count").location() == "Bar › Widgets › Workspaces");
  CHECK(setting("power.battery.suspend_after").location() == "Power");
  CHECK(setting("location.sunset").location() == "Night Light");
  CHECK(setting("launcher.display").location() == "Launcher");

  // The ten pages of SET-03, in order.
  CHECK(kPages.size() == 10);
  CHECK(page_title(kPages[0]) == "Appearance");
  CHECK(page_title(kPages[1]) == "Bar");
  CHECK(page_title(kPages[4]) == "Lock Screen");
  CHECK(page_title(kPages[7]) == "Sounds");
  CHECK(page_title(kPages[8]) == "Power");
  CHECK(page_title(kPages[9]) == "Night Light");
}

TEST_CASE("conditions are evaluated against a snapshot", "[schema]") {
  Snapshot snapshot;

  // WS-02: the count is shown only for the fixed type.
  const Condition& count_visible = *setting("widget.workspaces.count").visible_when;
  CHECK(snapshot.holds(count_visible));
  snapshot.set("widget.workspaces.type", std::string{"dynamic"});
  CHECK_FALSE(snapshot.holds(count_visible));

  // WS-13: Minimal forces labels on, so the switch is disabled in that style (the default).
  const Condition& labels_enabled = *setting("widget.workspaces.show_labels").enabled_when;
  CHECK_FALSE(snapshot.holds(labels_enabled));
  snapshot.set("widget.workspaces.style", std::string{"pills"});
  CHECK(snapshot.holds(labels_enabled));

  // NET-02: no label on a vertical bar.
  const Condition& label_enabled = *setting("widget.network.show_label").enabled_when;
  CHECK(snapshot.holds(label_enabled));
  snapshot.set("bar.position", std::string{"left"});
  CHECK_FALSE(snapshot.holds(label_enabled));

  // NL-06: the times are shown only for a custom schedule. The condition is on a boolean.
  const Condition& times_visible = *setting("location.sunset").visible_when;
  CHECK_FALSE(snapshot.holds(times_visible));
  snapshot.set("location.custom_schedule", true);
  CHECK(snapshot.holds(times_visible));
}

TEST_CASE("the generated reference covers every setting", "[schema][docs]") {
  // CFG-02: docs/CONFIG.md is generated from the schema.
  const std::string reference = generate_reference();
  for (const Setting& entry : Schema::instance().settings()) {
    INFO(entry.key);
    CHECK(reference.find("`" + entry.key + "`") != std::string::npos);
  }
  CHECK(reference.find("## Bar") != std::string::npos);
  CHECK(reference.find("## Power") != std::string::npos);
  CHECK(reference.find("## Wallpaper") != std::string::npos);
  CHECK(reference.find("## Lock Screen") != std::string::npos);
}

TEST_CASE("the generated default config loads back as the defaults", "[schema][docs]") {
  const LoadResult result = load_text(generate_default_config());
  CHECK(result.parsed);
  CHECK(result.problems.empty());
  CHECK(result.snapshot == Snapshot{});
}
