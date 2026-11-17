#pragma once

#include <gtkmm/widget.h>

namespace shelly::ui::bar {

  // The three lanes of a bar (BAR-11): Start at one end, End at the other, Center on
  // the bar's midpoint.
  //
  // When space runs out, the outer lanes shrink first, down to their minimum, while the
  // centre stays centred; inside a lane the widget that can give way does (the
  // active-window title, cut with an ellipsis). Only when an outer lane is at its
  // minimum does the centre move aside, and only as far as it must. Nothing overlaps.
  //
  // GtkCenterBox moves the centre as soon as an outer lane's natural size does not fit,
  // before anything shrinks, which is why this exists.
  class BarLanes : public Gtk::Widget {
  public:
    BarLanes(Gtk::Orientation orientation, Gtk::Widget& start, Gtk::Widget& center, Gtk::Widget& end);
    ~BarLanes() override;

  protected:
    Gtk::SizeRequestMode get_request_mode_vfunc() const override;
    void measure_vfunc(
        Gtk::Orientation orientation, int for_size, int& minimum, int& natural, int& minimum_baseline,
        int& natural_baseline
    ) const override;
    void size_allocate_vfunc(int width, int height, int baseline) override;

  private:
    Gtk::Orientation orientation_;
    Gtk::Widget& start_;
    Gtk::Widget& center_;
    Gtk::Widget& end_;
  };

} // namespace shelly::ui::bar
