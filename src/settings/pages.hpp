#pragma once

#include "core/config/schema.hpp"
#include "core/glyphs.hpp"

// Facts about the ten pages (SET-03) that are not settings.
namespace shelly::settings {

  // Each page's glyph in the sidebar: the reference's glyph for the same section of its
  // own Settings (src/shell/settings/settings_registry.cpp), as DS-32 asks. Night Light
  // has no section there and takes the reference's night-light glyph; Sounds is Shelly's
  // own page and takes a speaker.
  [[nodiscard]] constexpr glyphs::Glyph page_glyph(config::Page page) {
    using glyphs::glyph;
    switch (page) {
    case config::Page::Appearance:
      return glyph("adjustments-horizontal");
    case config::Page::Bar:
      return glyph("crop-3-2");
    case config::Page::Wallpaper:
      return glyph("paint");
    case config::Page::Launcher:
      return glyph("rocket");
    case config::Page::LockScreen:
      return glyph("lock");
    case config::Page::Notifications:
      return glyph("bell");
    case config::Page::Osd:
      return glyph("message-circle");
    case config::Page::Sounds:
      return glyph("device-speaker");
    case config::Page::Power:
      return glyph("bolt");
    case config::Page::NightLight:
      return glyph("moon");
    }
    return glyph("settings");
  }

  // The milestone that brings a page's first settings (requirements §10), for the
  // empty state of a page that has none yet.
  [[nodiscard]] constexpr int page_milestone(config::Page page) {
    switch (page) {
    case config::Page::Appearance:
      return 2;
    case config::Page::Bar:
      return 1;
    case config::Page::Wallpaper:
      return 6;
    case config::Page::Launcher:
      return 4;
    case config::Page::LockScreen:
      return 7;
    case config::Page::Notifications:
    case config::Page::Osd:
      return 5;
    case config::Page::Power:
    case config::Page::NightLight:
      return 8;
    case config::Page::Sounds:
      return 9;
    }
    return 0;
  }

} // namespace shelly::settings
