#pragma once

#include "core/config/schema.hpp"
#include "core/config/store.hpp"
#include "services/sound_player.hpp"
#include "services/system_font.hpp"
#include "settings/availability.hpp"

#include <functional>
#include <string>

namespace shelly::settings {

  // Where a page lives: one of the nine pages (SET-03), or a widget's sub-page under
  // Bar > Widgets (SET-34).
  struct Location {
    config::Page page = config::Page::Appearance;
    std::string subpage; // The widget's name as WidgetInfo has it; empty for the page itself.

    bool operator==(const Location&) const = default;
  };

  // What pages and rows need from the application. Outlives every page.
  struct Context {
    config::Store& store;
    services::SystemFont& system_font;
    // Whether each widget can show anything here, for the widget editor's hint (WGT-03).
    WidgetAvailability& availability;
    // Plays a sound the user is choosing, and checks that a file can be played (SND-10).
    services::SoundPlayer& sounds;
    // Opens a page or sub-page. Set by the window.
    std::function<void(const Location&)> navigate;
  };

} // namespace shelly::settings
