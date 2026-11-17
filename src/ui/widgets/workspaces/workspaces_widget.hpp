#pragma once

#include "compositor/workspace_model.hpp"
#include "ui/bar/bar_widget.hpp"

#include <gtkmm/box.h>
#include <gtkmm/button.h>
#include <gtkmm/label.h>
#include <vector>

namespace shelly::ui::bar {

  // The workspace indicators of one output (WS-01 to WS-18, MON-02;
  // docs/parity/workspaces.md).
  //
  //   Fixed      workspaces 1 to N, whether or not they exist yet (WS-10)
  //   Dynamic    the workspaces the compositor reports for this output
  //
  // Four styles (WS-13): Pills, Minimal, Circle and Rectangular. A click switches to
  // the workspace (WS-11); scrolling steps to the previous or next one (WS-12). An
  // urgent workspace is drawn in the urgent colour, without any flash (WS-16).
  //
  // What to show is worked out by compositor::build_indicators(); this class only
  // draws it and passes gestures on.
  class WorkspacesWidget final : public BarWidget {
  public:
    explicit WorkspacesWidget(const Context& context);

    void scroll(int steps) override;
    // WS-17: each indicator has its own hover, so the bar's tint stays off.
    [[nodiscard]] bool hover_tints_whole_widget() const override { return false; }

  private:
    struct Slot {
      Gtk::Button* button = nullptr;
      Gtk::Label* label = nullptr;
    };

    void apply_style();
    void apply_colors();
    void apply_sizes();
    void refresh();
    void show(const std::vector<compositor::Indicator>& indicators);
    void activate(const compositor::Indicator& indicator);
    [[nodiscard]] bool labels_shown() const;

    Gtk::Box row_;
    std::vector<Slot> slots_;
    std::vector<compositor::Indicator> indicators_;
    std::string style_class_;
  };

} // namespace shelly::ui::bar
