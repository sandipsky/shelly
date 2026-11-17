#include "ui/bar/bar_widget.hpp"

#include "core/tokens.hpp"

namespace shelly::ui::bar {

  Edge edge_from_config(const std::string& position) {
    if (position == "bottom") {
      return Edge::Bottom;
    }
    if (position == "left") {
      return Edge::Left;
    }
    if (position == "right") {
      return Edge::Right;
    }
    return Edge::Top;
  }

  BarWidget::BarWidget(const Context& context, std::string id)
      // BAR-12: on a vertical bar a widget stacks its glyph above its text.
      : Gtk::Box(context.vertical() ? Gtk::Orientation::VERTICAL : Gtk::Orientation::HORIZONTAL, tokens::space_1),
        context_(context), id_(std::move(id)) {
    add_css_class("shelly-bar-widget-pill");
  }

  BarWidget::~BarWidget() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  void BarWidget::set_available(bool available) {
    if (available_ == available) {
      return;
    }
    available_ = available;
    signal_changed_.emit();
  }

  void BarWidget::set_widget_tooltip(const Glib::ustring& tooltip) {
    if (tooltip_ == tooltip) {
      return;
    }
    tooltip_ = tooltip;
    signal_changed_.emit();
  }

  void BarWidget::watch(const std::string& key, sigc::slot<void()> slot) {
    connections_.emplace_back(context_.services.config.connect(key, std::move(slot)));
  }

  void BarWidget::keep(sigc::connection connection) { connections_.push_back(std::move(connection)); }

} // namespace shelly::ui::bar
