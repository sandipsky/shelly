#pragma once

#include "services/system_monitor.hpp"
#include "ui/bar/bar_widget.hpp"
#include "ui/bar/percent_label.hpp"
#include "ui/components/icon.hpp"

#include <memory>
#include <string>

namespace shelly::ui::bar {

  // The CPU, RAM, GPU and Disk widgets (CPU-01, CPU-02, RAM-01, RAM-02, GPU-01 to
  // GPU-13, DISK-01, DISK-02, DISK-10, SYS-01 to SYS-07; docs/parity/system-monitor.md):
  // a glyph with an optional value.
  //
  //   - CPU shows a chip, RAM a memory module, GPU a graphics card, Disk a storage drum
  //     (SYS-07).
  //   - Each has two values, and a click switches between them (SYS-03): usage or
  //     temperature for the CPU and the GPU, the percentage or the amount in use for
  //     RAM and for the root partition. Which one shows is a setting, so it lasts and
  //     every bar agrees. The tooltip carries both (SYS-04).
  //   - It samples only while shown (NFR-02): it holds a watch on the system monitor
  //     while widget.<id>.visible is on, value or not, since the tooltip needs current
  //     figures either way.
  //   - Glyph and value tint towards the error colour as the reference's do, by the
  //     value on show (D126, D290).
  class SysmonWidget final : public BarWidget {
  public:
    SysmonWidget(const Context& context, services::SystemMonitor::Metric metric);

    void primary_click() override;

  private:
    // What the widget would put on the bar right now.
    struct Shown {
      std::string text;
      std::string tooltip;     // Both values (SYS-04).
      double tint = 0.0;       // By the value on the bar.
      bool can_switch = false; // The other value exists on this machine (SYS-06).
    };

    [[nodiscard]] bool wants_second() const;
    [[nodiscard]] Shown shown() const;
    void sync_watch();
    void refresh();

    services::SystemMonitor& monitor_;
    services::SystemMonitor::Metric metric_;
    Icon icon_;
    PercentLabel value_;
    std::unique_ptr<services::SystemMonitor::Watch> watch_;
  };

} // namespace shelly::ui::bar
