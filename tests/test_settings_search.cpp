#include "core/config/schema.hpp"
#include "core/config/search.hpp"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

using namespace shelly::config;

namespace {

  std::vector<std::string> keys_for(std::string_view query) {
    std::vector<std::string> keys;
    for (const Setting* setting : search_settings(query, searchable_settings())) {
      keys.push_back(setting->key);
    }
    return keys;
  }

  bool finds(std::string_view query, std::string_view key) {
    const std::vector<std::string> keys = keys_for(query);
    return std::ranges::find(keys, key) != keys.end();
  }

  std::string first_for(std::string_view query) {
    const std::vector<std::string> keys = keys_for(query);
    return keys.empty() ? std::string{} : keys.front();
  }

} // namespace

TEST_CASE("search matches labels, keywords, descriptions, groups and pages", "[search]") {
  // SET-21.
  CHECK(finds("height", "bar.thickness"));                       // Label.
  CHECK(finds("thickness", "bar.thickness"));                    // Keyword.
  CHECK(finds("translucent", "bar.background_opacity"));         // Keyword.
  CHECK(finds("glyphs scale", "bar.font_size"));                 // Description.
  CHECK(finds("style", "bar.color"));                            // Group.
  CHECK(finds("appearance", "appearance.font_family"));          // Page.
  CHECK(finds("workspaces", "widget.workspaces.focused_color")); // Sub-page.
}

TEST_CASE("search ignores case and accepts parts of words", "[search]") {
  CHECK(finds("HEIGHT", "bar.thickness"));
  CHECK(finds("Opac", "bar.background_opacity"));
  CHECK(finds("paci", "bar.background_opacity"));
  CHECK(finds("work col", "widget.workspaces.urgent_color"));
}

TEST_CASE("every word of the query has to match", "[search]") {
  CHECK(finds("bar height", "bar.thickness"));
  CHECK_FALSE(finds("bar zebra", "bar.thickness"));
  CHECK(keys_for("zebra").empty());
}

TEST_CASE("an empty query finds nothing", "[search]") {
  CHECK(keys_for("").empty());
  CHECK(keys_for("   ").empty());
}

TEST_CASE("the best match comes first", "[search]") {
  // The label beats a description that mentions the word in passing.
  CHECK(first_for("opacity") == "bar.background_opacity");
  CHECK(first_for("time zone") == "widget.clock.timezone");
  // The whole label beats a label that only contains it.
  CHECK(first_for("format") == "widget.clock.format");
}

TEST_CASE("search covers only settings whose feature exists", "[search]") {
  // SET-25, kBuiltMilestone: auto-hide's On and Smart (M9) are not searchable yet; the
  // power timeouts and night light (M8) are.
  CHECK_FALSE(finds("auto-hide", "bar.autohide"));
  CHECK(finds("suspend", "power.battery.suspend_after"));
  CHECK(finds("night temperature", "nightlight.temperature_night"));
  for (const Setting* setting : searchable_settings()) {
    INFO(setting->key);
    CHECK(setting->is_built());
  }
}

TEST_CASE("the widget editor's settings are searchable", "[search]") {
  // SET-34: results can lead into the widget editor.
  CHECK(finds("show on bar clock", "widget.clock.visible"));
  CHECK(finds("start widgets", "bar.start"));
}
