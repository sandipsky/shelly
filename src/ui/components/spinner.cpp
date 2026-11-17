#include "ui/components/spinner.hpp"

namespace shelly::ui {

  Spinner::Spinner(IconSize size) : Icon(glyphs::glyph("loader-2"), size) {
    add_css_class("shelly-spinner");
    set_visible(false);
  }

  void Spinner::set_spinning(bool spinning) { set_visible(spinning); }

} // namespace shelly::ui
