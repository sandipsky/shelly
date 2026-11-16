#include "ui/components/icon.hpp"

#include <gtk/gtk.h>
#include <optional>
#include <pangomm/attributes.h>
#include <pangomm/attrlist.h>
#include <string>

namespace shelly::ui {

  namespace {

    const char* size_class(IconSize size) {
      switch (size) {
      case IconSize::Small:
        return "small";
      case IconSize::Panel:
        return "panel";
      case IconSize::Large:
        return "large";
      case IconSize::Hero:
        return "hero";
      case IconSize::Inherit:
        return "inherit";
      }
      return "panel";
    }

  } // namespace

  Icon::Icon(glyphs::Glyph glyph, IconSize size) {
    add_css_class("shelly-icon");
    add_css_class(size_class(size_));

    // The family comes from the font file itself (via the generated table), so the
    // stylesheet never has to know what the bundled font calls itself.
    Pango::AttrList attributes;
    auto family = Pango::Attribute::create_attr_family(Glib::ustring{std::string{glyphs::kFontFamily}});
    attributes.insert(family);
    set_attributes(attributes);

    set_halign(Gtk::Align::CENTER);
    set_valign(Gtk::Align::CENTER);
    set_can_target(false);

    // Decorative: the control that carries the icon supplies the accessible name
    // (NFR-06). Must be set before the widget is realized.
    g_object_set(gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_PRESENTATION, nullptr);

    set_glyph(glyph);
    set_icon_size(size);
  }

  void Icon::set_glyph(glyphs::Glyph glyph) { set_text(glyphs::to_utf8(glyph)); }

  bool Icon::set_glyph_name(std::string_view name) {
    const std::optional<char32_t> codepoint = glyphs::find_glyph(name);
    if (!codepoint) {
      return false;
    }
    set_text(glyphs::to_utf8(*codepoint));
    return true;
  }

  void Icon::set_icon_size(IconSize size) {
    remove_css_class(size_class(size_));
    size_ = size;
    add_css_class(size_class(size_));
  }

} // namespace shelly::ui
