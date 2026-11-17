#pragma once

#include <gtkmm/widget.h>
#include <sigc++/connection.h>

// Layout used only by the Settings window.
namespace shelly::settings {

  // Holds one child no wider than a maximum, centred in any extra width: pages are at
  // most tokens::settings_content_max_width wide (DESIGN.md). GTK has no max-width.
  class Clamp : public Gtk::Widget {
  public:
    // A managed child goes when the clamp does; a member child may go first.
    Clamp(Gtk::Widget& child, int maximum_width);
    ~Clamp() override;

  protected:
    Gtk::SizeRequestMode get_request_mode_vfunc() const override;
    void measure_vfunc(
        Gtk::Orientation orientation, int for_size, int& minimum, int& natural, int& minimum_baseline,
        int& natural_baseline
    ) const override;
    void size_allocate_vfunc(int width, int height, int baseline) override;

  private:
    void release_child();

    Gtk::Widget* child_;
    sigc::connection child_destroyed_;
    int maximum_width_;
  };

} // namespace shelly::settings
