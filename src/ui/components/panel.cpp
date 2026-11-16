#include "ui/components/panel.hpp"

#include "core/tokens.hpp"

namespace shelly::ui {

  Panel::Panel(const Glib::ustring& title)
      : Gtk::Box(Gtk::Orientation::VERTICAL, tokens::space_3), header_(Gtk::Orientation::HORIZONTAL, tokens::space_2),
        header_controls_(Gtk::Orientation::HORIZONTAL, tokens::space_1),
        content_(Gtk::Orientation::VERTICAL, tokens::space_3) {
    add_css_class("shelly-panel");

    header_.add_css_class("shelly-panel-header");
    title_.add_css_class("shelly-panel-title");
    title_.set_xalign(0.0F);
    title_.set_hexpand(true);
    title_.set_ellipsize(Pango::EllipsizeMode::END);
    header_.append(title_);
    header_controls_.set_valign(Gtk::Align::CENTER);
    header_.append(header_controls_);
    append(header_);

    // The panel is as tall as its content; a caller that wants it to fill a surface
    // sets vexpand on the panel itself.
    content_.add_css_class("shelly-panel-content");
    append(content_);

    set_title(title);
  }

  void Panel::set_title(const Glib::ustring& title) {
    title_.set_text(title);
    refresh_header();
  }

  void Panel::add_header_control(Gtk::Widget& control) {
    control.set_valign(Gtk::Align::CENTER);
    header_controls_.append(control);
    has_controls_ = true;
    refresh_header();
  }

  void Panel::add(Gtk::Widget& child) { content_.append(child); }

  void Panel::refresh_header() { header_.set_visible(!title_.get_text().empty() || has_controls_); }

} // namespace shelly::ui
