#include "ui/components/chip.hpp"

#include "core/tokens.hpp"
#include "ui/components/icon.hpp"

namespace shelly::ui {

  namespace {

    const char* tone_class(Chip::Tone tone) {
      switch (tone) {
      case Chip::Tone::Neutral:
        return "neutral";
      case Chip::Tone::Accent:
        return "accent";
      case Chip::Tone::Error:
        return "error";
      }
      return "neutral";
    }

  } // namespace

  Chip::Chip(const Glib::ustring& label, Tone tone, std::optional<glyphs::Glyph> icon)
      : Gtk::Box(Gtk::Orientation::HORIZONTAL, tokens::space_1), label_(label) {
    add_css_class("shelly-chip");
    add_css_class(tone_class(tone_));
    set_halign(Gtk::Align::START);
    set_valign(Gtk::Align::CENTER);

    if (icon) {
      append(*Gtk::make_managed<Icon>(*icon, IconSize::Small));
    }
    label_.set_ellipsize(Pango::EllipsizeMode::END);
    append(label_);
    set_tone(tone);
  }

  void Chip::set_text(const Glib::ustring& label) { label_.set_text(label); }

  void Chip::set_tone(Tone tone) {
    remove_css_class(tone_class(tone_));
    tone_ = tone;
    add_css_class(tone_class(tone_));
  }

} // namespace shelly::ui
