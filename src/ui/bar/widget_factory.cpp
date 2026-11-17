#include "ui/bar/widget_factory.hpp"

#include "ui/widgets/active_window/active_window_widget.hpp"
#include "ui/widgets/clock/clock_widget.hpp"
#include "ui/widgets/workspaces/workspaces_widget.hpp"

namespace shelly::ui::bar {

  std::unique_ptr<BarWidget> create_widget(std::string_view id, const Context& context) {
    // M1: Workspaces, Active window and Clock. The other twelve arrive with M3 to M6.
    if (id == "workspaces") {
      return std::make_unique<WorkspacesWidget>(context);
    }
    if (id == "active_window") {
      return std::make_unique<ActiveWindowWidget>(context);
    }
    if (id == "clock") {
      return std::make_unique<ClockWidget>(context);
    }
    return nullptr;
  }

} // namespace shelly::ui::bar
