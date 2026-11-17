#include "ui/components/rotated_bin.hpp"

#include <gtk/gtk.h>

namespace shelly::ui {

  RotatedBin::RotatedBin() {
    add_css_class("shelly-rotated");
    // Managed, the bin is finalized by GTK before gtkmm runs its destructor, and GTK
    // wants the child gone by then.
    signal_destroy().connect([this] { unset_child(); });
  }

  RotatedBin::~RotatedBin() { unset_child(); }

  void RotatedBin::set_child(Gtk::Widget& child) {
    unset_child();
    child_ = &child;
    child.set_parent(*this);
    // If the child is destroyed first, forget it instead of unparenting a dead widget.
    child.signal_destroy().connect([this] { child_ = nullptr; });
  }

  void RotatedBin::unset_child() {
    if (child_ != nullptr) {
      child_->unparent();
      child_ = nullptr;
    }
  }

  void RotatedBin::set_rotation(Rotation rotation) {
    if (rotation_ == rotation) {
      return;
    }
    rotation_ = rotation;
    queue_resize();
  }

  Gtk::SizeRequestMode RotatedBin::get_request_mode_vfunc() const { return Gtk::SizeRequestMode::CONSTANT_SIZE; }

  void RotatedBin::measure_vfunc(
      Gtk::Orientation orientation, int for_size, int& minimum, int& natural, int& minimum_baseline,
      int& natural_baseline
  ) const {
    minimum = 0;
    natural = 0;
    minimum_baseline = -1;
    natural_baseline = -1;
    if (child_ == nullptr || !child_->get_visible()) {
      return;
    }

    // Turned sideways, our width is the child's height and the other way round.
    Gtk::Orientation child_orientation = orientation;
    if (rotation_ != Rotation::None) {
      child_orientation =
          orientation == Gtk::Orientation::HORIZONTAL ? Gtk::Orientation::VERTICAL : Gtk::Orientation::HORIZONTAL;
    }
    int ignored_minimum_baseline = -1;
    int ignored_natural_baseline = -1;
    child_->measure(child_orientation, for_size, minimum, natural, ignored_minimum_baseline, ignored_natural_baseline);
  }

  void RotatedBin::size_allocate_vfunc(int width, int height, int) {
    if (child_ == nullptr || !child_->get_visible()) {
      return;
    }

    GskTransform* transform = nullptr; // gtk_widget_allocate() takes ownership.
    int child_width = width;
    int child_height = height;

    // With y pointing down, GSK's positive angles turn clockwise on screen.
    if (rotation_ == Rotation::Clockwise) {
      child_width = height;
      child_height = width;
      const graphene_point_t offset = GRAPHENE_POINT_INIT(static_cast<float>(width), 0.0F);
      transform = gsk_transform_rotate(gsk_transform_translate(nullptr, &offset), 90.0F);
    } else if (rotation_ == Rotation::CounterClockwise) {
      child_width = height;
      child_height = width;
      const graphene_point_t offset = GRAPHENE_POINT_INIT(0.0F, static_cast<float>(height));
      transform = gsk_transform_rotate(gsk_transform_translate(nullptr, &offset), -90.0F);
    }
    gtk_widget_allocate(child_->gobj(), child_width, child_height, -1, transform);
  }

} // namespace shelly::ui
