#pragma once

#include <gdkmm/texture.h>
#include <gtkmm/widget.h>

namespace shelly::ui {

  // A picture shown at a fixed size, cropped to its centre to cover it (DS-20): a
  // notification's image in a toast or in the history (square), a wallpaper in the picker.
  // Unlike Gtk::Picture it never asks for more room than its size, whatever the picture's
  // own size. Rounded corners come from the container, which clips (overflow hidden).
  class Thumbnail : public Gtk::Widget {
  public:
    Thumbnail(const Glib::RefPtr<Gdk::Texture>& texture, int size);
    Thumbnail(const Glib::RefPtr<Gdk::Texture>& texture, int width, int height);

    void set_size(int size);
    void set_size(int width, int height);
    // The picture; null draws nothing (one still loading).
    void set_texture(const Glib::RefPtr<Gdk::Texture>& texture);

  protected:
    void measure_vfunc(
        Gtk::Orientation orientation, int for_size, int& minimum, int& natural, int& minimum_baseline,
        int& natural_baseline
    ) const override;
    void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override;

  private:
    Glib::RefPtr<Gdk::Texture> texture_;
    int width_;
    int height_;
  };

} // namespace shelly::ui
