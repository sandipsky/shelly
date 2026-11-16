#include "ui/components/swatch.hpp"

#include "core/tokens.hpp"

#include <algorithm>
#include <numbers>

namespace shelly::ui {

  namespace {

    void set_source(const Cairo::RefPtr<Cairo::Context>& context, Rgba color) {
      context->set_source_rgba(color.r / 255.0, color.g / 255.0, color.b / 255.0, color.a / 255.0);
    }

  } // namespace

  Swatch::Swatch(std::optional<Rgba> color) : color_(color) {
    add_css_class("shelly-swatch");
    set_content_width(tokens::swatch_size);
    set_content_height(tokens::swatch_size);
    set_halign(Gtk::Align::CENTER);
    set_valign(Gtk::Align::CENTER);
    set_can_target(false);
    set_draw_func(sigc::mem_fun(*this, &Swatch::draw));
    set_visible(color_.has_value());
  }

  void Swatch::set_color(std::optional<Rgba> color) {
    color_ = color;
    set_visible(color_.has_value());
    queue_draw();
  }

  void Swatch::draw(const Cairo::RefPtr<Cairo::Context>& context, int width, int height) const {
    if (!color_) {
      return;
    }
    const double border = tokens::border_width;
    const double radius = std::min(width, height) / 2.0 - border / 2.0;

    context->arc(width / 2.0, height / 2.0, radius, 0.0, 2.0 * std::numbers::pi);
    set_source(context, *color_);
    context->fill_preserve();
    // A hairline ring keeps dark colours visible on the dark surface.
    set_source(context, tokens::outline_variant);
    context->set_line_width(border);
    context->stroke();
  }

} // namespace shelly::ui
