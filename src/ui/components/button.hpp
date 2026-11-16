#pragma once

#include "core/glyphs.hpp"

#include <gtkmm/button.h>
#include <gtkmm/label.h>
#include <optional>

namespace shelly::ui {

  // A text button, optionally with a leading glyph (DS-20).
  //   Default      neutral action
  //   Primary      the one main action of a surface
  //   Destructive  an action that removes or discards something
  class Button : public Gtk::Button {
  public:
    enum class Variant { Default, Primary, Destructive };

    explicit Button(
        const Glib::ustring& label, Variant variant = Variant::Default, std::optional<glyphs::Glyph> icon = std::nullopt
    );

    void set_variant(Variant variant);
    void set_text(const Glib::ustring& label);

  private:
    Gtk::Label label_;
    Variant variant_ = Variant::Default;
  };

} // namespace shelly::ui
