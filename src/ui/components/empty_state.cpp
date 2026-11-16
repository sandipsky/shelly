#include "ui/components/empty_state.hpp"

#include "core/tokens.hpp"
#include "ui/components/icon.hpp"

namespace shelly::ui {

  EmptyState::EmptyState(glyphs::Glyph glyph, const Glib::ustring& title, const Glib::ustring& description)
      : Gtk::Box(Gtk::Orientation::VERTICAL, tokens::space_2) {
    add_css_class("shelly-empty");
    set_halign(Gtk::Align::CENTER);
    set_valign(Gtk::Align::CENTER);
    set_hexpand(true);
    set_vexpand(true);

    append(*Gtk::make_managed<Icon>(glyph, IconSize::Hero));

    title_.add_css_class("shelly-empty-title");
    title_.set_justify(Gtk::Justification::CENTER);
    append(title_);

    description_.add_css_class("shelly-empty-description");
    description_.set_justify(Gtk::Justification::CENTER);
    description_.set_wrap(true);
    description_.set_max_width_chars(48);
    append(description_);

    set_title(title);
    set_description(description);
  }

  void EmptyState::set_title(const Glib::ustring& title) { title_.set_text(title); }

  void EmptyState::set_description(const Glib::ustring& description) {
    description_.set_text(description);
    description_.set_visible(!description.empty());
  }

} // namespace shelly::ui
