#pragma once

#include <gdkmm/texture.h>
#include <gtkmm/widget.h>

namespace shelly::ui {

  // A picture shown as a square of a fixed size, cropped to its centre to cover it (DS-20):
  // a notification's image in a toast or in the history. Unlike Gtk::Picture it never asks
  // for more room than its size, whatever the picture's own size. Rounded corners come from
  // the container, which clips (overflow hidden).
  class Thumbnail : public Gtk::Widget {
  public:
    Thumbnail(const Glib::RefPtr<Gdk::Texture>& texture, int size);

    void set_size(int size);

  protected:
    void measure_vfunc(
        Gtk::Orientation orientation, int for_size, int& minimum, int& natural, int& minimum_baseline,
        int& natural_baseline
    ) const override;
    void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override;

  private:
    Glib::RefPtr<Gdk::Texture> texture_;
    int size_;
  };

} // namespace shelly::ui
