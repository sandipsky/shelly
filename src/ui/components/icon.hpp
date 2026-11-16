#pragma once

#include "core/glyphs.hpp"

#include <gtkmm/label.h>
#include <string_view>

namespace shelly::ui {

  // Sizes from the icon tokens. Inherit follows the surrounding text size, which is
  // how bar icons scale with Bar > Font size (BAR-05).
  enum class IconSize { Small, Panel, Large, Hero, Inherit };

  // A Tabler glyph (DS-30). Every glyph in the UI is one of these; nothing else draws
  // an icon from the font.
  //
  //   Icon icon{glyphs::glyph("settings")};   // An unknown name fails the build (DS-31).
  class Icon : public Gtk::Label {
  public:
    explicit Icon(glyphs::Glyph glyph, IconSize size = IconSize::Panel);

    void set_glyph(glyphs::Glyph glyph);

    // For names that arrive at run time, such as widget.launcher.icon. Returns false
    // and keeps the current glyph when the font has no outline glyph of that name.
    bool set_glyph_name(std::string_view name);

    void set_icon_size(IconSize size);

  private:
    IconSize size_ = IconSize::Panel;
  };

} // namespace shelly::ui
