#include "ui/components/color_button.hpp"

#include "core/tokens.hpp"
#include "ui/components/tooltip.hpp"

#include <format>
#include <gtk/gtk.h>
#include <optional>
#include <string_view>

namespace shelly::ui {

  namespace {

    struct PresetSpec {
      std::string_view role; // As tokens::color_for_role() names it.
      std::string_view name;
    };

    // Two rows: the surface ramp and text colours with the accents of the palette, then
    // the GNOME accents of Appendix C. All of them are tokens (DS-10).
    constexpr PresetSpec kPresets[] = {
        {"surface", "Surface"},
        {"surface_container_low", "Surface container low"},
        {"surface_container", "Surface container"},
        {"surface_container_high", "Surface container high"},
        {"outline_variant", "Outline variant"},
        {"on_surface_variant", "On surface variant"},
        {"on_surface", "On surface"},
        {"primary", "Primary"},
        {"tertiary", "Tertiary"},
        {"gnome:blue", "Blue"},
        {"gnome:teal", "Teal"},
        {"gnome:green", "Green"},
        {"gnome:yellow", "Yellow"},
        {"gnome:orange", "Orange"},
        {"gnome:red", "Red"},
        {"gnome:pink", "Pink"},
        {"gnome:purple", "Purple"},
        {"gnome:slate", "Slate"},
    };
    constexpr int kColumns = 9;

  } // namespace

  ColorButton::ColorButton() : Gtk::Box(Gtk::Orientation::HORIZONTAL, 0), color_(tokens::surface) {
    add_css_class("shelly-color-button");
    set_halign(Gtk::Align::END);
    set_valign(Gtk::Align::CENTER);

    swatch_.set_content_width(tokens::icon_size_small);
    swatch_.set_content_height(tokens::icon_size_small);
    swatch_button_.set_child(swatch_);
    swatch_button_.add_css_class("shelly-color-swatch-button");
    set_tooltip(swatch_button_, "Choose a colour");
    gtk_accessible_update_property(
        GTK_ACCESSIBLE(swatch_button_.gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, "Choose a colour", -1
    );
    swatch_button_.set_valign(Gtk::Align::CENTER);

    // The hex field, with the swatch button at its start.
    field_.prepend(swatch_button_);
    field_.entry().set_width_chars(8);
    field_.entry().set_max_width_chars(8);
    field_.entry().add_css_class("shelly-numeric");
    field_.signal_committed().connect([this](const Glib::ustring& text) {
      if (const std::optional<Rgba> parsed = parse_hex_color(text.raw())) {
        choose(*parsed);
        return;
      }
      // A palette role, where allowed; the GNOME accents are presets, not roles.
      const std::optional<Rgba> role =
          roles_ && !text.raw().starts_with("gnome:") ? tokens::color_for_role(text.raw()) : std::nullopt;
      if (role) {
        choose_role(text.raw(), *role);
        return;
      }
      field_.set_error(
          roles_ ? "Not a colour. Use a palette role such as primary, or a hex value such as #0B0B0E."
                 : "Not a colour. Use a hex value such as #0B0B0E."
      );
    });
    append(field_);

    grid_.add_css_class("shelly-color-presets");
    grid_.set_row_spacing(tokens::space_1);
    grid_.set_column_spacing(tokens::space_1);
    int index = 0;
    for (const PresetSpec& spec : kPresets) {
      const std::optional<Rgba> color = tokens::color_for_role(spec.role);
      if (!color) {
        continue;
      }
      auto* swatch = Gtk::make_managed<Swatch>(*color);
      swatch->set_content_width(tokens::icon_size_panel);
      swatch->set_content_height(tokens::icon_size_panel);
      auto* button = Gtk::make_managed<Gtk::Button>();
      button->add_css_class("shelly-color-preset");
      button->set_child(*swatch);
      const std::string name = std::format("{} {}", spec.name, to_hex(*color));
      set_tooltip(*button, name);
      gtk_accessible_update_property(GTK_ACCESSIBLE(button->gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, name.c_str(), -1);
      button->signal_clicked().connect([this, value = *color] {
        popover_.popdown();
        choose(value);
      });
      grid_.attach(*button, index % kColumns, index / kColumns);
      presets_.push_back(Preset{*color, button});
      ++index;
    }

    popover_.add_css_class("shelly-dropdown-popover");
    popover_.set_has_arrow(false);
    popover_.set_position(Gtk::PositionType::BOTTOM);
    popover_.set_offset(0, tokens::space_1);
    popover_.set_child(grid_);
    popover_.set_parent(swatch_button_);
    popover_.signal_closed().connect([this] { swatch_button_.set_active(false); });
    swatch_button_.signal_toggled().connect([this] {
      if (swatch_button_.get_active()) {
        popover_.popup();
        for (const Preset& preset : presets_) {
          if (preset.color == color_) {
            preset.button->grab_focus();
          }
        }
      } else {
        popover_.popdown();
      }
    });

    set_color(color_);
  }

  ColorButton::~ColorButton() { popover_.unparent(); }

  void ColorButton::set_color(Rgba color) {
    color_ = color;
    value_ = to_hex(color);
    swatch_.set_color(color);
    field_.set_text(value_);
    field_.set_error({});
    refresh_presets();
  }

  void ColorButton::allow_roles() {
    roles_ = true;
    // Room for "surface_container_high".
    field_.entry().set_width_chars(16);
    field_.entry().set_max_width_chars(16);
  }

  void ColorButton::set_value(const std::string& value) {
    if (const std::optional<Rgba> color = parse_hex_color(value)) {
      set_color(*color);
      return;
    }
    const std::optional<Rgba> role = tokens::color_for_role(value);
    color_ = role.value_or(tokens::surface);
    value_ = value;
    swatch_.set_color(color_);
    field_.set_text(value_);
    field_.set_error({});
    refresh_presets();
  }

  void ColorButton::choose(Rgba color) {
    const bool changed = color != color_ || value_ != to_hex(color);
    set_color(color);
    if (changed) {
      signal_changed_.emit(color);
      signal_value_changed_.emit(value_);
    }
  }

  void ColorButton::choose_role(const std::string& role, Rgba color) {
    const bool changed = role != value_;
    set_value(role);
    if (changed) {
      signal_changed_.emit(color);
      signal_value_changed_.emit(value_);
    }
  }

  void ColorButton::refresh_presets() {
    for (const Preset& preset : presets_) {
      if (preset.color == color_) {
        preset.button->add_css_class("selected");
      } else {
        preset.button->remove_css_class("selected");
      }
    }
  }

} // namespace shelly::ui
