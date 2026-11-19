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

  Gtk::PositionType inward_of(Edge edge) {
    switch (edge) {
    case Edge::Top:
      return Gtk::PositionType::BOTTOM;
    case Edge::Bottom:
      return Gtk::PositionType::TOP;
    case Edge::Left:
      return Gtk::PositionType::RIGHT;
    case Edge::Right:
      return Gtk::PositionType::LEFT;
    }
    return Gtk::PositionType::BOTTOM;
  }

  Gtk::PositionType position_of(Edge edge) {
    switch (edge) {
    case Edge::Top:
      return Gtk::PositionType::TOP;
    case Edge::Bottom:
      return Gtk::PositionType::BOTTOM;
    case Edge::Left:
      return Gtk::PositionType::LEFT;
    case Edge::Right:
      return Gtk::PositionType::RIGHT;
    }
    return Gtk::PositionType::TOP;
  }

  void BarWidget::toggle_panel(
      const std::string& panel_id, std::function<Gtk::Widget*()> build, ui::PanelPlacement placement,
      std::string layer_namespace
  ) {
    // The host spans the bar's thickness and carries the hover tint, so it is the anchor
    // (DS-40: it keeps the tint while the popup is open).
    Gtk::Widget* anchor = get_parent() != nullptr ? get_parent() : this;
    services().panels.toggle(
        ui::PanelRequest{
            .id = panel_id,
            .anchor = anchor,
            .monitor = {},
            .bar_edge = position_of(context_.edge),
            .placement = placement,
            .layer_namespace = std::move(layer_namespace),
            .build = std::move(build),
        }
    );
  }

  bool BarWidget::panel_open(const std::string& panel_id) const {
    const Gtk::Widget* anchor = get_parent() != nullptr ? get_parent() : this;
    return services().panels.is_open(panel_id, anchor);
  }

} // namespace shelly::ui::bar
