#include "ui/widgets/active_window/active_window_widget.hpp"

#include "core/tokens.hpp"

#include <cmath>
#include <filesystem>
#include <gdkmm/display.h>
#include <gtkmm/icontheme.h>

namespace shelly::ui::bar {

  namespace {

    // AW-04: the title's longest extent. The reference allows the title 240 px at its
    // 14 px text; counted in characters the limit follows the bar's font size.
    constexpr int kTitleMaxChars = 34;

    // Glyphs are this much larger than the bar's text (--shelly-bar-glyph-scale).
    constexpr double kGlyphScale = 1.25;

    // One line, single spaces: some applications put line breaks in their titles.
    std::string single_line(const std::string& text) {
      std::string out;
      bool pending_space = false;
      for (const char c : text) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f') {
          pending_space = !out.empty();
          continue;
        }
        if (pending_space) {
          out.push_back(' ');
          pending_space = false;
        }
        out.push_back(c);
      }
      return out;
    }

  } // namespace

  ActiveWindowWidget::ActiveWindowWidget(const Context& context)
      : BarWidget(context, "active_window"), fallback_icon_(glyphs::glyph("app-window"), IconSize::Inherit) {
    add_css_class("shelly-active-window");

    app_icon_.add_css_class("shelly-active-window-icon");
    app_icon_.set_valign(Gtk::Align::CENTER);
    app_icon_.set_halign(Gtk::Align::CENTER);
    append(app_icon_);
    append(fallback_icon_);

    title_.add_css_class("shelly-bar-text");
    title_.set_single_line_mode(true);
    title_.set_ellipsize(Pango::EllipsizeMode::END);
    title_.set_max_width_chars(kTitleMaxChars);
    title_.set_xalign(0.0F);

    if (on_vertical_bar()) {
      // AW-05: bottom to top on a left bar, top to bottom on a right one.
      rotated_.set_rotation(
          context.edge == Edge::Left ? RotatedBin::Rotation::CounterClockwise : RotatedBin::Rotation::Clockwise
      );
      rotated_.set_child(title_);
      rotated_.set_halign(Gtk::Align::CENTER);
      append(rotated_);
    } else {
      append(title_);
    }

    keep(compositor().signal_active_window_changed().connect([this] { refresh(); }));
    keep(compositor().signal_availability_changed().connect([this] { refresh(); }));
    // Icons and names can only be resolved once the applications have been read.
    keep(services().apps.signal_changed().connect([this] {
      icon_resolved_ = false;
      refresh();
    }));
    for (const char* key :
         {"widget.active_window.display", "widget.active_window.text", "widget.active_window.empty_text",
          "widget.active_window.bold", "bar.font_size"}) {
      watch(key, [this] {
        icon_resolved_ = false;
        refresh();
      });
    }
    refresh();
  }

  void ActiveWindowWidget::refresh() {
    const std::string display = settings().get_string("widget.active_window.display");
    const bool wants_icon = display != "text";
    const bool wants_text = display != "icon";

    // WGT-02: Bold means 700; otherwise the bar's weight.
    if (settings().get_bool("widget.active_window.bold")) {
      title_.add_css_class("bold");
    } else {
      title_.remove_css_class("bold");
    }

    Gtk::Widget& title_holder = on_vertical_bar() ? static_cast<Gtk::Widget&>(rotated_) : title_;
    const std::optional<compositor::Window>& window = compositor().active_window();

    if (!window) {
      // AW-07: the configured text and no icon, or nothing at all (WGT-03).
      const std::string empty_text = single_line(settings().get_string("widget.active_window.empty_text"));
      app_icon_.set_visible(false);
      fallback_icon_.set_visible(false);
      title_.set_text(empty_text);
      title_holder.set_visible(!empty_text.empty());
      set_widget_tooltip("");
      set_available(!empty_text.empty());
      return;
    }

    // A window without a title is shown by its app id, in the bar and in the tooltip.
    std::string title = single_line(window->title);
    if (title.empty()) {
      title = window->app_id;
    }
    // AW-08: the title, or the name of the application's desktop entry (the app id
    // where it has none).
    const std::string name = single_line(services::application_name(services().apps.entries(), window->app_id));
    const bool by_name = settings().get_string("widget.active_window.text") == "app_name";
    const std::string& shown = by_name && !name.empty() ? name : title;
    title_.set_text(shown);
    title_holder.set_visible(wants_text && !shown.empty());

    if (wants_icon) {
      refresh_icon(window->app_id);
    } else {
      app_icon_.set_visible(false);
      fallback_icon_.set_visible(false);
    }

    // Tooltip: the full title and the application's name.
    set_widget_tooltip(name.empty() || name == title ? title : title + " — " + name);
    set_available(true);
  }

  // AW-04: the icon of the window's desktop entry; a generic glyph when there is none.
  void ActiveWindowWidget::refresh_icon(const std::string& app_id) {
    const int size = static_cast<int>(std::lround(kGlyphScale * bar_font_size()));
    app_icon_.set_pixel_size(size);

    if (!icon_resolved_ || icon_app_id_ != app_id) {
      icon_app_id_ = app_id;
      icon_resolved_ = true;

      icon_found_ = false;
      const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default();
      const Glib::RefPtr<Gtk::IconTheme> theme = display ? Gtk::IconTheme::get_for_display(display) : nullptr;
      for (const std::string& name : services::icon_candidates(services().apps.entries(), app_id)) {
        if (name.starts_with('/')) {
          // Icon= may be a file.
          std::error_code error;
          if (std::filesystem::exists(name, error)) {
            app_icon_.set(name);
            icon_found_ = true;
            break;
          }
        } else if (theme && theme->has_icon(name)) {
          app_icon_.set_from_icon_name(name);
          icon_found_ = true;
          break;
        }
      }
    }
    // Same application as before: what was resolved for it still stands.
    app_icon_.set_visible(icon_found_);
    fallback_icon_.set_visible(!icon_found_);
  }

  // AW-06. With no active window, clicks do nothing.
  void ActiveWindowWidget::primary_click() {
    if (compositor().active_window()) {
      compositor().toggle_maximize();
    }
  }

  void ActiveWindowWidget::secondary_click() {
    if (compositor().active_window()) {
      compositor().close_active_window();
    }
  }

} // namespace shelly::ui::bar
