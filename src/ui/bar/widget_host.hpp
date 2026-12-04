#pragma once

#include "core/scroll.hpp"
#include "ui/bar/bar_widget.hpp"

#include <gtkmm/box.h>
#include <memory>
#include <sigc++/connection.h>
#include <vector>

namespace shelly::ui::bar {

  // The frame around one bar widget. It applies what is the same for all seventeen
  // (WGT-01 to WGT-04), so that no widget has to:
  //
  //   visibility   widget.<id>.visible, and nothing at all while the widget has
  //                nothing to show (WGT-03)
  //   hover        the soft tint of DS-40, without changing the widget's size
  //   tooltip      the widget's text, styled like every other tooltip (DS-41)
  //   gestures     left click, right click and scroll, passed to the widget (DS-44)
  //   scroll       one wheel notch is one step; touchpad swipes are accumulated (DS-43)
  class WidgetHost : public Gtk::Box {
  public:
    WidgetHost(std::unique_ptr<BarWidget> widget, config::Store& config, ui::PanelManager& panels);
    ~WidgetHost() override;

    [[nodiscard]] BarWidget& widget() { return *widget_; }

  protected:
    bool contains_vfunc(double x, double y) const override;

  private:
    void refresh();

    std::unique_ptr<BarWidget> widget_;
    // Takes up what a reserved minimum length leaves after the widget (D260).
    std::unique_ptr<Gtk::Box> slack_;
    config::Store& config_;
    ui::PanelManager& panels_;
    std::string visible_key_;
    ScrollStepper scroll_;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::ui::bar
