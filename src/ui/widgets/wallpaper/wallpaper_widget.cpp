#include "ui/widgets/wallpaper/wallpaper_widget.hpp"

#include "ui/panels/shell_panels.hpp"

namespace shelly::ui::bar {

  WallpaperWidget::WallpaperWidget(const Context& context)
      : BarWidget(context, "wallpaper"), icon_(glyphs::glyph("library-photo"), IconSize::Inherit) {
    add_css_class("shelly-wallpaper");
    icon_.set_halign(Gtk::Align::CENTER);
    append(icon_);
    set_widget_tooltip("Wallpaper");
  }

  void WallpaperWidget::primary_click() {
    const bool near = settings().get_bool("widget.wallpaper.open_near_widget");
    toggle_panel(
        kWallpaperPanel, wallpaper_panel(services()), near ? ui::PanelPlacement::NearWidget : ui::PanelPlacement::Centre
    );
  }

} // namespace shelly::ui::bar
