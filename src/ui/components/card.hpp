#pragma once

#include <gtkmm/box.h>
#include <gtkmm/label.h>

namespace shelly::ui {

  // A titled group of rows (DS-20, SET-04): the title sits above a bordered card, and
  // the card's children are separated by hairlines.
  class Card : public Gtk::Box {
  public:
    explicit Card(const Glib::ustring& title = {});

    void set_title(const Glib::ustring& title);

    // Adds a child to the card, below the ones already there. Usually a Row.
    void add(Gtk::Widget& child);

    [[nodiscard]] Gtk::Box& body() { return body_; }

  private:
    Gtk::Label title_;
    Gtk::Box body_;
  };

} // namespace shelly::ui
