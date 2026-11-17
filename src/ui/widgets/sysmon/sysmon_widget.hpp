#pragma once

#include "services/system_monitor.hpp"
#include "ui/bar/bar_widget.hpp"
#include "ui/bar/percent_label.hpp"
#include "ui/components/icon.hpp"

#include <memory>

namespace shelly::ui::bar {

  // The CPU and RAM widgets (CPU-01, RAM-01, SYS-01, SYS-02;
  // docs/parity/system-monitor.md): a glyph with an optional percentage.
  //
  //   - CPU shows the reference's speedometer, RAM its chip (DS-32).
  //   - It samples only while shown (NFR-02): it holds a watch on the system monitor
  //     while widget.<id>.visible is on, percentage or not, since the tooltip needs a
  //     current value either way.
  //   - Glyph and value tint towards the error colour as the reference's do: from 50 %
  //     CPU and 60 % RAM, fully at 90 % (D126).
  //   - No gestures (DS-44).
  class SysmonWidget final : public BarWidget {
  public:
    SysmonWidget(const Context& context, services::SystemMonitor::Metric metric);

  private:
    void sync_watch();
    void refresh();

    services::SystemMonitor& monitor_;
    services::SystemMonitor::Metric metric_;
    Icon icon_;
    PercentLabel value_;
    std::unique_ptr<services::SystemMonitor::Watch> watch_;
  };

} // namespace shelly::ui::bar
