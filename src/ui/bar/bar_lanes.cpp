#include "ui/bar/bar_lanes.hpp"

#include <algorithm>

namespace shelly::ui::bar {

  namespace {

    struct Sizes {
      int minimum = 0;
      int natural = 0;
    };

    Sizes measure_child(const Gtk::Widget& child, Gtk::Orientation orientation, int for_size) {
      Sizes sizes;
      if (!child.get_visible()) {
        return sizes;
      }
      int minimum_baseline = -1;
      int natural_baseline = -1;
      child.measure(orientation, for_size, sizes.minimum, sizes.natural, minimum_baseline, natural_baseline);
      return sizes;
    }

  } // namespace

  BarLanes::BarLanes(Gtk::Orientation orientation, Gtk::Widget& start, Gtk::Widget& center, Gtk::Widget& end)
      : orientation_(orientation), start_(start), center_(center), end_(end) {
    add_css_class("shelly-bar-lanes");
    start_.set_parent(*this);
    center_.set_parent(*this);
    end_.set_parent(*this);
  }

  BarLanes::~BarLanes() {
    start_.unparent();
    center_.unparent();
    end_.unparent();
  }

  Gtk::SizeRequestMode BarLanes::get_request_mode_vfunc() const { return Gtk::SizeRequestMode::CONSTANT_SIZE; }

  void BarLanes::measure_vfunc(
      Gtk::Orientation orientation, int for_size, int& minimum, int& natural, int& minimum_baseline,
      int& natural_baseline
  ) const {
    minimum_baseline = -1;
    natural_baseline = -1;
    const Sizes start = measure_child(start_, orientation, -1);
    const Sizes center = measure_child(center_, orientation, -1);
    const Sizes end = measure_child(end_, orientation, -1);
    (void)for_size;

    if (orientation == orientation_) {
      // Along the bar: everything at its minimum must fit. Naturally, the centre sits in
      // the middle with the longer outer lane on both sides of it.
      minimum = start.minimum + center.minimum + end.minimum;
      natural = center.natural + 2 * std::max(start.natural, end.natural);
    } else {
      // Across the bar: the thickest lane.
      minimum = std::max({start.minimum, center.minimum, end.minimum});
      natural = std::max({start.natural, center.natural, end.natural});
    }
  }

  void BarLanes::size_allocate_vfunc(int width, int height, int /*baseline*/) {
    const bool horizontal = orientation_ == Gtk::Orientation::HORIZONTAL;
    const int length = horizontal ? width : height;
    const int thickness = horizontal ? height : width;

    const Sizes start = measure_child(start_, orientation_, thickness);
    const Sizes center = measure_child(center_, orientation_, thickness);
    const Sizes end = measure_child(end_, orientation_, thickness);

    // The centre lane at its natural length, on the midpoint, unless the bar is too short
    // for even the outer lanes' minimum beside it.
    int center_length = std::clamp(center.natural, center.minimum, std::max(center.minimum, length));
    center_length = std::min(center_length, std::max(center.minimum, length - start.minimum - end.minimum));
    int center_start = (length - center_length) / 2;

    // An outer lane that cannot shrink enough pushes the centre aside, no further than needed.
    if (start.minimum > center_start) {
      center_start = start.minimum;
    }
    if (end.minimum > length - center_start - center_length) {
      center_start = std::max(start.minimum, length - center_length - end.minimum);
    }

    // The outer lanes get what is left on their side, up to their natural length.
    const int start_length = std::clamp(start.natural, start.minimum, std::max(start.minimum, center_start));
    const int end_room = length - center_start - center_length;
    const int end_length = std::clamp(end.natural, end.minimum, std::max(end.minimum, end_room));

    const auto place = [horizontal, thickness](Gtk::Widget& child, int position, int size) {
      if (!child.get_visible()) {
        return;
      }
      const Gtk::Allocation allocation =
          horizontal ? Gtk::Allocation{position, 0, size, thickness} : Gtk::Allocation{0, position, thickness, size};
      child.size_allocate(allocation, -1);
    };
    place(start_, 0, start_length);
    place(center_, center_start, center_length);
    place(end_, length - end_length, end_length);
  }

} // namespace shelly::ui::bar
