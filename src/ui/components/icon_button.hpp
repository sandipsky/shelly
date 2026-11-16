#pragma once

#include "core/glyphs.hpp"
#include "ui/components/icon.hpp"

#include <gtkmm/button.h>

namespace shelly::ui {

  // A button that shows only a glyph (DS-20). Because it has no text, it always takes
  // a name: that name is both its tooltip (DS-41) and its accessible name (NFR-06).
  class IconButton : public Gtk::Button {
  public:
    enum class Size { Small, Normal, Large };

    IconButton(glyphs::Glyph glyph, const Glib::ustring& name, Size size = Size::Normal);

    void set_glyph(glyphs::Glyph glyph);
    // Changes the tooltip and the accessible name together.
    void set_name_text(const Glib::ustring& name);

  private:
    Icon icon_;
  };

} // namespace shelly::ui
