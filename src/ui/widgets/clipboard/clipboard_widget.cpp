#include "ui/widgets/clipboard/clipboard_widget.hpp"

#include "ui/panels/shell_panels.hpp"

namespace shelly::ui::bar {

  ClipboardWidget::ClipboardWidget(const Context& context)
      : BarWidget(context, "clipboard"), icon_(glyphs::glyph("clipboard"), IconSize::Inherit) {
    add_css_class("shelly-clipboard-widget");
    icon_.set_halign(Gtk::Align::CENTER);
    append(icon_);
    set_widget_tooltip("Clipboard history");
    keep(services().clipboard.signal_availability().connect([this] { refresh(); }));
    watch("widget.clipboard.enabled", [this] { refresh(); });
    refresh();
  }

  void ClipboardWidget::refresh() { set_available(!services().clipboard.unavailable_reason().has_value()); }

  void ClipboardWidget::primary_click() {
    toggle_panel(kClipboardPanel, clipboard_panel(services()), ui::PanelPlacement::Centre);
  }

} // namespace shelly::ui::bar
