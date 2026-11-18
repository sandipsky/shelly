#include "ui/widgets/session/session_widget.hpp"

#include "ui/panels/shell_panels.hpp"

namespace shelly::ui::bar {

  SessionWidget::SessionWidget(const Context& context)
      : BarWidget(context, "session"), icon_(glyphs::glyph("power"), IconSize::Inherit) {
    add_css_class("shelly-session");
    icon_.set_halign(Gtk::Align::CENTER);
    append(icon_);
    set_widget_tooltip("Session");
  }

  void SessionWidget::primary_click() {
    const bool near = settings().get_bool("widget.session.open_near_widget");
    toggle_panel(
        kSessionPanel, session_panel(services()), near ? ui::PanelPlacement::NearWidget : ui::PanelPlacement::Centre
    );
  }

} // namespace shelly::ui::bar
