#include "ui/notifications/notification_ui.hpp"

#include "core/color.hpp"
#include "core/tokens.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/thumbnail.hpp"

#include <algorithm>
#include <cmath>
#include <gdkmm/display.h>
#include <glibmm/bytes.h>
#include <gtkmm/icontheme.h>
#include <gtkmm/image.h>
#include <gtkmm/picture.h>

namespace shelly::ui::notification_ui {

  namespace {

    std::vector<std::string> words(std::string_view text) {
      std::vector<std::string> out;
      std::string word;
      for (const char c : text) {
        if (std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '-' || c == '_') {
          word.push_back(c);
        } else if (!word.empty()) {
          out.push_back(std::move(word));
          word.clear();
        }
      }
      if (!word.empty()) {
        out.push_back(std::move(word));
      }
      return out;
    }

  } // namespace

  std::optional<glyphs::Glyph> glyph_named(std::string_view name) {
    if (name.empty() || name.ends_with("-filled")) {
      return std::nullopt;
    }
    const std::optional<char32_t> codepoint = glyphs::find_glyph(name);
    return codepoint ? std::optional<glyphs::Glyph>{glyphs::Glyph{*codepoint}} : std::nullopt;
  }

  Glib::RefPtr<Gdk::Texture> texture_for(const notifications::Image& image) {
    if (!image.usable()) {
      return {};
    }
    const auto size = static_cast<gsize>(image.row_stride) * static_cast<gsize>(image.height);
    GBytes* bytes = g_bytes_new(image.data.data(), std::min<gsize>(size, image.data.size()));
    GdkTexture* texture = gdk_memory_texture_new(
        image.width, image.height, image.has_alpha ? GDK_MEMORY_R8G8B8A8 : GDK_MEMORY_R8G8B8, bytes,
        static_cast<gsize>(image.row_stride)
    );
    g_bytes_unref(bytes);
    return Glib::wrap(texture);
  }

  Gtk::Widget* make_icon(const notifications::Notification& notification, int pixels) {
    if (const std::optional<glyphs::Glyph> glyph = glyph_named(notification.glyph)) {
      return Gtk::make_managed<Icon>(*glyph, IconSize::Large);
    }
    if (notification.image) {
      if (const Glib::RefPtr<Gdk::Texture> texture = texture_for(*notification.image)) {
        return Gtk::make_managed<Thumbnail>(texture, pixels);
      }
    }
    const Glib::RefPtr<Gtk::IconTheme> theme = Gtk::IconTheme::get_for_display(Gdk::Display::get_default());
    if (!notification.icon.empty() && theme && theme->has_icon(notification.icon)) {
      auto* image = Gtk::make_managed<Gtk::Image>();
      image->set_from_icon_name(notification.icon);
      image->set_pixel_size(pixels);
      return image;
    }
    return Gtk::make_managed<Icon>(glyphs::glyph("bell"), IconSize::Large);
  }

  std::string activation_token() {
    GdkDisplay* display = gdk_display_get_default();
    if (display == nullptr) {
      return {};
    }
    GdkAppLaunchContext* context = gdk_display_get_app_launch_context(display);
    char* token = g_app_launch_context_get_startup_notify_id(G_APP_LAUNCH_CONTEXT(context), nullptr, nullptr);
    std::string result = token != nullptr ? std::string{token} : std::string{};
    g_free(token);
    g_object_unref(context);
    return result;
  }

  bool selects(std::string_view selector, const Glib::RefPtr<Gdk::Monitor>& monitor) {
    if (!monitor || selector.empty()) {
      return false;
    }
    if (monitor->get_connector() == Glib::ustring{std::string{selector}}) {
      return true;
    }
    for (const Glib::ustring& text : {monitor->get_description(), monitor->get_manufacturer(), monitor->get_model()}) {
      for (const std::string& word : words(text.raw())) {
        if (word == selector) {
          return true;
        }
      }
    }
    return false;
  }

  std::vector<Glib::RefPtr<Gdk::Monitor>> all_monitors() {
    std::vector<Glib::RefPtr<Gdk::Monitor>> out;
    const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default();
    if (!display) {
      return out;
    }
    const Glib::RefPtr<Gio::ListModel> monitors = display->get_monitors();
    for (guint i = 0; i < monitors->get_n_items(); ++i) {
      if (auto monitor = std::dynamic_pointer_cast<Gdk::Monitor>(monitors->get_object(i))) {
        out.push_back(std::move(monitor));
      }
    }
    return out;
  }

  std::vector<Glib::RefPtr<Gdk::Monitor>> selected_monitors(const std::vector<std::string>& selectors) {
    std::vector<Glib::RefPtr<Gdk::Monitor>> all = all_monitors();
    if (selectors.empty()) {
      return all;
    }
    std::vector<Glib::RefPtr<Gdk::Monitor>> chosen;
    for (const Glib::RefPtr<Gdk::Monitor>& monitor : all) {
      if (std::ranges::any_of(selectors, [&monitor](const std::string& selector) {
            return selects(selector, monitor);
          })) {
        chosen.push_back(monitor);
      }
    }
    // None of them connected: every output, so nothing disappears silently.
    return chosen.empty() ? all : chosen;
  }

  Glib::RefPtr<Gdk::Monitor> monitor_named(const std::string& connector) {
    for (const Glib::RefPtr<Gdk::Monitor>& monitor : all_monitors()) {
      if (monitor->get_connector() == connector) {
        return monitor;
      }
    }
    return {};
  }

  std::string css_color(const std::string& spec, double alpha) {
    std::optional<Rgba> color = parse_hex_color(spec);
    if (!color) {
      color = tokens::color_for_role(spec);
    }
    Rgba value = color.value_or(tokens::outline_variant);
    value.a = static_cast<std::uint8_t>(std::lround(std::clamp(alpha, 0.0, 1.0) * 255.0));
    return to_css(value);
  }

} // namespace shelly::ui::notification_ui
