#pragma once

#include "core/color.hpp"
#include "ui/components/swatch.hpp"
#include "ui/components/text_field.hpp"

#include <gtkmm/box.h>
#include <gtkmm/grid.h>
#include <gtkmm/popover.h>
#include <gtkmm/togglebutton.h>
#include <sigc++/signal.h>
#include <vector>

namespace shelly::ui {

  // A colour button with a hex field (BAR-04): the field takes any colour as #RRGGBB
  // or #RGB, and the swatch at its start opens a palette of the design's own colours
  // to pick from. GTK's colour chooser is not used: it is a stock-themed dialog (DS-21).
  //
  // It opens a popover, so it must never be used on a lock surface (ARCH-24).
  class ColorButton : public Gtk::Box {
  public:
    ColorButton();
    ~ColorButton() override;

    // Does not emit signal_changed(): a value set from code is not a user edit.
    void set_color(Rgba color);
    [[nodiscard]] Rgba color() const { return color_; }

    // Lets the field also take a palette role such as "outline_variant" (the reference's
    // colour specs, NOT-02, OSD-01). Values then travel as text: set_value() shows a role
    // or a hex colour, and signal_value_changed() reports what was chosen.
    void allow_roles();
    void set_value(const std::string& value);

    // Emitted when the user picks a preset or commits a valid hex value.
    [[nodiscard]] sigc::signal<void(Rgba)>& signal_changed() { return signal_changed_; }
    // The same, as text: a hex value, or a role when roles are allowed.
    [[nodiscard]] sigc::signal<void(const std::string&)>& signal_value_changed() { return signal_value_changed_; }

  private:
    struct Preset {
      Rgba color;
      Gtk::Button* button;
    };

    void choose(Rgba color);
    void choose_role(const std::string& role, Rgba color);
    void refresh_presets();

    TextField field_;
    Gtk::ToggleButton swatch_button_;
    Swatch swatch_;
    Gtk::Popover popover_;
    Gtk::Grid grid_;
    std::vector<Preset> presets_;
    Rgba color_;
    bool roles_ = false;
    std::string value_; // What the field shows: a hex value, or a role.
    sigc::signal<void(Rgba)> signal_changed_;
    sigc::signal<void(const std::string&)> signal_value_changed_;
  };

} // namespace shelly::ui
