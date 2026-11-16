#pragma once

#include "core/color.hpp"

#include <gtkmm/drawingarea.h>
#include <optional>

namespace shelly::ui {

  // A small filled circle showing one colour: the swatches of a colour dropdown
  // (WS-15) and of the colour button (BAR-04). Draws nothing when it has no colour.
  class Swatch : public Gtk::DrawingArea {
  public:
    explicit Swatch(std::optional<Rgba> color = std::nullopt);

    void set_color(std::optional<Rgba> color);

  private:
    void draw(const Cairo::RefPtr<Cairo::Context>& context, int width, int height) const;

    std::optional<Rgba> color_;
  };

} // namespace shelly::ui
