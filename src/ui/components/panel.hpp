#pragma once

#include <gtkmm/box.h>
#include <gtkmm/label.h>

namespace shelly::ui {

  // The body of a floating surface (DS-20): popups, panels, the launcher. A rounded,
  // bordered surface with an optional header (title on the left, controls on the right)
  // above its content.
  //
  // This is only what the panel looks like. Which layer surface it sits on, where it
  // opens and how it closes belong to the panel manager (DS-42).
  class Panel : public Gtk::Box {
  public:
    explicit Panel(const Glib::ustring& title = {});

    void set_title(const Glib::ustring& title);

    // A control at the right end of the header: a close button, a switch, "Clear all".
    void add_header_control(Gtk::Widget& control);

    // Adds a child to the content area, below the ones already there.
    void add(Gtk::Widget& child);

    [[nodiscard]] Gtk::Box& content() { return content_; }

  private:
    void refresh_header();

    Gtk::Box header_;
    Gtk::Label title_;
    Gtk::Box header_controls_;
    Gtk::Box content_;
    bool has_controls_ = false;
  };

} // namespace shelly::ui
