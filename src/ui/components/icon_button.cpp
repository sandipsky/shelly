#include "ui/components/icon_button.hpp"

#include "ui/components/tooltip.hpp"

#include <gtk/gtk.h>

namespace shelly::ui {

  namespace {

    IconSize icon_size(IconButton::Size size) {
      switch (size) {
      case IconButton::Size::Small:
        return IconSize::Small;
      case IconButton::Size::Normal:
        return IconSize::Panel;
      case IconButton::Size::Large:
        return IconSize::Large; // DS: 24 px glyphs on large buttons.
      }
      return IconSize::Panel;
    }

  } // namespace

  IconButton::IconButton(glyphs::Glyph glyph, const Glib::ustring& name, Size size) : icon_(glyph, icon_size(size)) {
    add_css_class("shelly-icon-button");
    if (size == Size::Small) {
      add_css_class("small");
    } else if (size == Size::Large) {
      add_css_class("large");
    }
    set_child(icon_);
    set_halign(Gtk::Align::CENTER);
    set_valign(Gtk::Align::CENTER);
    set_name_text(name);
  }

  void IconButton::set_glyph(glyphs::Glyph glyph) { icon_.set_glyph(glyph); }

  void IconButton::set_name_text(const Glib::ustring& name) {
    set_tooltip(*this, name);
    gtk_accessible_update_property(GTK_ACCESSIBLE(gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, name.c_str(), -1);
  }

} // namespace shelly::ui
