#pragma once

#include "core/glyphs.hpp"
#include "core/notifications.hpp"

#include <gdkmm/monitor.h>
#include <gdkmm/texture.h>
#include <gtkmm/widget.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// What toasts and the history panel share (docs/parity/notifications.md): a
// notification's picture, an activation token for the application, and which outputs a
// `monitors` list selects.
namespace shelly::ui::notification_ui {

  // A glyph named at run time (Shelly's own notifications name theirs); outline only.
  [[nodiscard]] std::optional<glyphs::Glyph> glyph_named(std::string_view name);

  // The picture of an image hint, or null when the pixels cannot be used.
  [[nodiscard]] Glib::RefPtr<Gdk::Texture> texture_for(const notifications::Image& image);

  // A managed widget for the notification's slot, `pixels` square: its picture, its
  // icon-theme icon, its glyph, or the bell (docs/parity/notifications.md, "Images").
  [[nodiscard]] Gtk::Widget* make_icon(const notifications::Notification& notification, int pixels);

  // An XDG activation token for the application whose notification was clicked, so it
  // may raise its window; empty when the compositor gives none.
  [[nodiscard]] std::string activation_token();

  // Whether `selector` names this output: its connector exactly, or a whole word of its
  // description, manufacturer or model (the reference's monitor selectors).
  [[nodiscard]] bool selects(std::string_view selector, const Glib::RefPtr<Gdk::Monitor>& monitor);

  // The outputs a `monitors` list picks: all of them when the list is empty or names
  // none that is connected (MON-04, as in the reference).
  [[nodiscard]] std::vector<Glib::RefPtr<Gdk::Monitor>> selected_monitors(const std::vector<std::string>& selectors);

  // Every output, in GDK's order.
  [[nodiscard]] std::vector<Glib::RefPtr<Gdk::Monitor>> all_monitors();

  // The output named by a connector, or null.
  [[nodiscard]] Glib::RefPtr<Gdk::Monitor> monitor_named(const std::string& connector);

  // CSS for a colour spec (NOT-02, OSD-01): a palette role or a hex colour, with alpha.
  [[nodiscard]] std::string css_color(const std::string& spec, double alpha = 1.0);

} // namespace shelly::ui::notification_ui
