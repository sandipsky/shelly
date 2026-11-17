#pragma once

#include <gtkmm/widget.h>

namespace shelly::ui {

  // A container that shows its one child turned by a quarter turn (ARCH-22).
  //
  // GTK 4 labels cannot be rotated: GtkLabel has no angle property. Anything that
  // turns text sideways goes through this container instead, which swaps the axes
  // when measuring and allocates the child through a transform. The first user is the
  // active-window title on a vertical bar (AW-05).
  class RotatedBin : public Gtk::Widget {
  public:
    enum class Rotation {
      None,
      Clockwise,        // Text reads top to bottom: for a bar on the right edge.
      CounterClockwise, // Text reads bottom to top: for a bar on the left edge.
    };

    RotatedBin();
    ~RotatedBin() override;

    // The bin does not own the child: the caller keeps it alive (a member, or a
    // managed widget) and the bin unparents it when either goes away.
    void set_child(Gtk::Widget& child);
    void unset_child();

    void set_rotation(Rotation rotation);
    [[nodiscard]] Rotation rotation() const { return rotation_; }

  protected:
    Gtk::SizeRequestMode get_request_mode_vfunc() const override;
    void measure_vfunc(
        Gtk::Orientation orientation, int for_size, int& minimum, int& natural, int& minimum_baseline,
        int& natural_baseline
    ) const override;
    void size_allocate_vfunc(int width, int height, int baseline) override;

  private:
    Gtk::Widget* child_ = nullptr;
    Rotation rotation_ = Rotation::None;
  };

} // namespace shelly::ui
