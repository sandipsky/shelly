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

    // Emitted when the user picks a preset or commits a valid hex value.
    [[nodiscard]] sigc::signal<void(Rgba)>& signal_changed() { return signal_changed_; }

  private:
    struct Preset {
      Rgba color;
      Gtk::Button* button;
    };

    void choose(Rgba color);
    void refresh_presets();

    TextField field_;
    Gtk::ToggleButton swatch_button_;
    Swatch swatch_;
    Gtk::Popover popover_;
    Gtk::Grid grid_;
    std::vector<Preset> presets_;
    Rgba color_;
    sigc::signal<void(Rgba)> signal_changed_;
  };

} // namespace shelly::ui
