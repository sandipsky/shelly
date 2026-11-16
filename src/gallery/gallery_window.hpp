#pragma once

#include <gtkmm/applicationwindow.h>
#include <gtkmm/box.h>

namespace shelly::gallery {

  // One window listing every component of ui/components/ in every state (DS-52).
  // States that normally need a pointer or the keyboard (hover, pressed, focused) are
  // forced on, so a single screenshot shows them all.
  class GalleryWindow : public Gtk::ApplicationWindow {
  public:
    GalleryWindow();

  private:
    void add_assets(Gtk::Box& column);
    void add_colors(Gtk::Box& column);
    void add_type_and_icons(Gtk::Box& column);
    void add_buttons(Gtk::Box& column);
    void add_toggles(Gtk::Box& column);
    void add_inputs(Gtk::Box& column);
    void add_feedback(Gtk::Box& column);
    void add_containers(Gtk::Box& column);
    void add_reorderable(Gtk::Box& column);
    void add_floating(Gtk::Box& column);
  };

} // namespace shelly::gallery
