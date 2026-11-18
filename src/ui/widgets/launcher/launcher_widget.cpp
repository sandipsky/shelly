#include "ui/widgets/launcher/launcher_widget.hpp"

#include "core/paths.hpp"
#include "ui/panels/shell_panels.hpp"

#include <gio/gio.h>

namespace shelly::ui::bar {

  namespace {

    constexpr std::string_view kBundled = "bundled:";
    constexpr std::string_view kFile = "file:";

    // A file shown through GTK's icon loading: at the icon size, and recoloured with the
    // text colour when its name ends in "-symbolic.svg".
    void set_file_icon(Gtk::Image& image, const std::string& path) {
      GFile* file = g_file_new_for_path(path.c_str());
      GIcon* icon = g_file_icon_new(file);
      gtk_image_set_from_gicon(image.gobj(), icon);
      g_object_unref(icon);
      g_object_unref(file);
    }

  } // namespace

  std::optional<std::filesystem::path> launcher_icon_file(std::string_view value) {
    if (value.starts_with(kBundled)) {
      const std::string_view name = value.substr(kBundled.size());
      // A bare name only: no way out of the folder.
      if (name.empty() || name.find('/') != std::string_view::npos || name.starts_with(".")) {
        return std::filesystem::path{};
      }
      return paths::data_dir() / "icons" / "launcher" / (std::string{name} + ".svg");
    }
    if (value.starts_with(kFile)) {
      return std::filesystem::path{std::string{value.substr(kFile.size())}};
    }
    return std::nullopt;
  }

  LauncherWidget::LauncherWidget(const Context& context)
      : BarWidget(context, "launcher"), glyph_(glyphs::glyph("search"), IconSize::Inherit) {
    add_css_class("shelly-launcher-widget");
    glyph_.set_halign(Gtk::Align::CENTER);
    image_.add_css_class("shelly-launcher-widget-image");
    image_.set_halign(Gtk::Align::CENTER);
    text_.add_css_class("shelly-bar-text");
    text_.set_ellipsize(Pango::EllipsizeMode::END);
    text_.set_max_width_chars(24);
    append(glyph_);
    append(image_);
    append(text_);
    for (const char* key :
         {"widget.launcher.display", "widget.launcher.icon", "widget.launcher.text", "widget.launcher.bold"}) {
      watch(key, [this] { refresh(); });
    }
    set_widget_tooltip("Launcher");
    refresh();
  }

  void LauncherWidget::refresh() {
    const std::string display = settings().get_string("widget.launcher.display");
    const bool with_icon = display != "text";
    const bool with_text = display != "icon";

    // LW-02: a glyph, a bundled SVG or a file; anything unusable shows the default glyph.
    const std::string icon = settings().get_string("widget.launcher.icon");
    bool image_shown = false;
    if (const std::optional<std::filesystem::path> file = launcher_icon_file(icon)) {
      std::error_code error;
      if (!file->empty() && std::filesystem::is_regular_file(*file, error)) {
        set_file_icon(image_, file->string());
        image_shown = true;
      }
      glyph_.set_glyph(glyphs::glyph("search"));
    } else if (icon.empty() || !glyph_.set_glyph_name(icon)) {
      glyph_.set_glyph(glyphs::glyph("search"));
    }
    image_.set_visible(with_icon && image_shown);
    glyph_.set_visible(with_icon && !image_shown);

    // LW-03, LW-04 (WGT-02: Bold is 700, else the bar's weight).
    text_.set_text(settings().get_string("widget.launcher.text"));
    text_.set_visible(with_text && !text_.get_text().empty());
    if (settings().get_bool("widget.launcher.bold")) {
      text_.add_css_class("bold");
    } else {
      text_.remove_css_class("bold");
    }
    // A text-only widget with no text still needs something to click.
    if (!with_icon && !text_.get_visible()) {
      glyph_.set_visible(true);
    }
  }

  void LauncherWidget::primary_click() {
    // LCH-02: centred, on this bar's output; its own layer namespace (ARCH-25).
    toggle_panel(kLauncherPanel, launcher_panel(services()), ui::PanelPlacement::Centre, kLauncherNamespace);
  }

} // namespace shelly::ui::bar
