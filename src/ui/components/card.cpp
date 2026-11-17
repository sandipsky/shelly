#include "ui/components/card.hpp"

#include "core/tokens.hpp"

namespace shelly::ui {

  Card::Card(const Glib::ustring& title)
      : Gtk::Box(Gtk::Orientation::VERTICAL, tokens::space_2), body_(Gtk::Orientation::VERTICAL, 0) {
    add_css_class("shelly-card-group");

    title_.add_css_class("shelly-card-title");
    title_.set_xalign(0.0F);
    title_.set_ellipsize(Pango::EllipsizeMode::END);
    append(title_);

    body_.add_css_class("shelly-card");
    // Children with a background (a highlighted row) stay inside the rounded corners.
    body_.set_overflow(Gtk::Overflow::HIDDEN);
    append(body_);

    set_title(title);
  }

  void Card::set_title(const Glib::ustring& title) {
    title_.set_text(title);
    title_.set_visible(!title.empty());
  }

  void Card::add(Gtk::Widget& child) { body_.append(child); }

} // namespace shelly::ui
