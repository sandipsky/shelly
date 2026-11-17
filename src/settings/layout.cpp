#include "settings/layout.hpp"

#include <algorithm>
#include <gtk/gtk.h>

namespace shelly::settings {

  namespace {

    struct Size {
      int minimum = 0;
      int natural = 0;
    };

    Size measure_child(const Gtk::Widget& widget, Gtk::Orientation orientation, int for_size) {
      Size size;
      int minimum_baseline = -1;
      int natural_baseline = -1;
      widget.measure(orientation, for_size, size.minimum, size.natural, minimum_baseline, natural_baseline);
      return size;
    }

    void allocate(Gtk::Widget& child, int x, int y, int width, int height) {
      const graphene_point_t offset = GRAPHENE_POINT_INIT(static_cast<float>(x), static_cast<float>(y));
      // gtk_widget_allocate() takes ownership of the transform.
      gtk_widget_allocate(child.gobj(), width, height, -1, gsk_transform_translate(nullptr, &offset));
    }

  } // namespace

  Clamp::Clamp(Gtk::Widget& child, int maximum_width) : child_(&child), maximum_width_(maximum_width) {
    child.set_parent(*this);
    // A child that is a member of something else may be destroyed before the clamp.
    child_destroyed_ = child.signal_destroy().connect([this] { child_ = nullptr; });
    // A managed clamp is finalized by GTK before gtkmm runs its destructor, and GTK
    // wants the children gone by then: let go of the child when GTK disposes the clamp.
    signal_destroy().connect([this] { release_child(); });
  }

  Clamp::~Clamp() { release_child(); }

  void Clamp::release_child() {
    child_destroyed_.disconnect();
    if (child_ != nullptr) {
      child_->unparent(); // A managed child goes with it.
      child_ = nullptr;
    }
  }

  Gtk::SizeRequestMode Clamp::get_request_mode_vfunc() const { return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH; }

  void Clamp::measure_vfunc(
      Gtk::Orientation orientation, int for_size, int& minimum, int& natural, int& minimum_baseline,
      int& natural_baseline
  ) const {
    minimum = 0;
    natural = 0;
    minimum_baseline = -1;
    natural_baseline = -1;
    if (child_ == nullptr) {
      return;
    }
    if (orientation == Gtk::Orientation::HORIZONTAL) {
      const Size size = measure_child(*child_, orientation, -1);
      minimum = size.minimum;
      natural = std::max(size.minimum, std::min(size.natural, maximum_width_));
      return;
    }
    int width = -1;
    if (for_size >= 0) {
      const int child_minimum = measure_child(*child_, Gtk::Orientation::HORIZONTAL, -1).minimum;
      width = std::max(child_minimum, std::min(for_size, maximum_width_));
    }
    const Size size = measure_child(*child_, orientation, width);
    minimum = size.minimum;
    natural = size.natural;
  }

  void Clamp::size_allocate_vfunc(int width, int height, int) {
    if (child_ == nullptr) {
      return;
    }
    const int minimum = measure_child(*child_, Gtk::Orientation::HORIZONTAL, -1).minimum;
    const int child_width = std::max(minimum, std::min(width, maximum_width_));
    allocate(*child_, std::max(0, (width - child_width) / 2), 0, child_width, height);
  }

} // namespace shelly::settings
