#pragma once

#include "core/glyphs.hpp"

#include <gtkmm/box.h>
#include <gtkmm/label.h>
#include <optional>

namespace shelly::ui {

  // A small pill that labels a state (DS-20): "Connected", "Charging", "Not available".
  // Not interactive. Accent and Error use colour because they signal state (DS-02).
  class Chip : public Gtk::Box {
  public:
    enum class Tone { Neutral, Accent, Error };

    explicit Chip(
        const Glib::ustring& label, Tone tone = Tone::Neutral, std::optional<glyphs::Glyph> icon = std::nullopt
    );

    void set_text(const Glib::ustring& label);
    void set_tone(Tone tone);

  private:
    Gtk::Label label_;
    Tone tone_ = Tone::Neutral;
  };

} // namespace shelly::ui
