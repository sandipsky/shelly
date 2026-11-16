#include "ui/components/button.hpp"

#include "core/tokens.hpp"
#include "ui/components/icon.hpp"

#include <gtkmm/box.h>

namespace shelly::ui {

  namespace {

    const char* variant_class(Button::Variant variant) {
      switch (variant) {
      case Button::Variant::Default:
        return "default";
      case Button::Variant::Primary:
        return "primary";
      case Button::Variant::Destructive:
        return "destructive";
      }
      return "default";
    }

  } // namespace

  Button::Button(const Glib::ustring& label, Variant variant, std::optional<glyphs::Glyph> icon) : label_(label) {
    add_css_class("shelly-button");
    add_css_class(variant_class(variant_));

    auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    content->set_halign(Gtk::Align::CENTER);
    if (icon) {
      content->append(*Gtk::make_managed<Icon>(*icon, IconSize::Panel));
    }
    label_.set_ellipsize(Pango::EllipsizeMode::END);
    content->append(label_);
    set_child(*content);

    set_valign(Gtk::Align::CENTER);
    set_variant(variant);
  }

  void Button::set_variant(Variant variant) {
    remove_css_class(variant_class(variant_));
    variant_ = variant;
    add_css_class(variant_class(variant_));
  }

  void Button::set_text(const Glib::ustring& label) { label_.set_text(label); }

} // namespace shelly::ui
