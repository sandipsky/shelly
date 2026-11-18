#include "ui/components/thumbnail.hpp"

#include <algorithm>
#include <gtkmm/snapshot.h>

namespace shelly::ui {

  Thumbnail::Thumbnail(const Glib::RefPtr<Gdk::Texture>& texture, int size) : Thumbnail(texture, size, size) {}

  Thumbnail::Thumbnail(const Glib::RefPtr<Gdk::Texture>& texture, int width, int height)
      : texture_(texture), width_(width), height_(height) {
    add_css_class("shelly-thumbnail");
    set_overflow(Gtk::Overflow::HIDDEN);
  }

  void Thumbnail::set_size(int size) { set_size(size, size); }

  void Thumbnail::set_size(int width, int height) {
    if (width != width_ || height != height_) {
      width_ = width;
      height_ = height;
      queue_resize();
    }
  }

  void Thumbnail::set_texture(const Glib::RefPtr<Gdk::Texture>& texture) {
    if (texture != texture_) {
      texture_ = texture;
      queue_draw();
    }
  }

  void Thumbnail::measure_vfunc(
      Gtk::Orientation orientation, int, int& minimum, int& natural, int& minimum_baseline, int& natural_baseline
  ) const {
    minimum = orientation == Gtk::Orientation::HORIZONTAL ? width_ : height_;
    natural = minimum;
    minimum_baseline = -1;
    natural_baseline = -1;
  }

  void Thumbnail::snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) {
    if (!texture_) {
      return;
    }
    const auto width = static_cast<float>(get_width());
    const auto height = static_cast<float>(get_height());
    const auto picture_width = static_cast<float>(texture_->get_width());
    const auto picture_height = static_cast<float>(texture_->get_height());
    if (width <= 0.0F || height <= 0.0F || picture_width <= 0.0F || picture_height <= 0.0F) {
      return;
    }
    // Cover: scale until both sides fill, then centre; the clip crops the rest.
    const float scale = std::max(width / picture_width, height / picture_height);
    const float drawn_width = picture_width * scale;
    const float drawn_height = picture_height * scale;
    graphene_rect_t bounds = GRAPHENE_RECT_INIT(0.0F, 0.0F, width, height);
    graphene_rect_t drawn =
        GRAPHENE_RECT_INIT((width - drawn_width) / 2.0F, (height - drawn_height) / 2.0F, drawn_width, drawn_height);
    GtkSnapshot* raw = snapshot->gobj();
    gtk_snapshot_push_clip(raw, &bounds);
    gtk_snapshot_append_scaled_texture(raw, texture_->gobj(), GSK_SCALING_FILTER_TRILINEAR, &drawn);
    gtk_snapshot_pop(raw);
  }

} // namespace shelly::ui
