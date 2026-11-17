#include "ui/widgets/sysmon/sysmon_widget.hpp"

#include "core/sysmon.hpp"
#include "ui/components/stylesheet.hpp"

#include <cmath>
#include <format>
#include <map>
#include <string>

namespace shelly::ui::bar {

  namespace {

    using Metric = services::SystemMonitor::Metric;

    const char* id_of(Metric metric) { return metric == Metric::Cpu ? "cpu" : "ram"; }

    glyphs::Glyph glyph_of(Metric metric) {
      // The reference's choices (cpu-usage and memory resolve to these), as in the widget editor.
      return metric == Metric::Cpu ? glyphs::glyph("brand-speedtest") : glyphs::glyph("cpu");
    }

    // One fragment per metric: every bar shows the same value, so they share it. Written
    // only when the tint changes by a visible step.
    void apply_tint(Metric metric, double tint) {
      static std::map<Metric, int> applied;
      const int step = static_cast<int>(std::lround(tint * 100.0));
      const auto found = applied.find(metric);
      if (found != applied.end() && found->second == step) {
        return;
      }
      applied[metric] = step;
      const std::string id = id_of(metric);
      set_runtime_css(
          "sysmon-" + id,
          step == 0 ? std::string{}
                    : std::format(
                          ".shelly-bar-widget-{} > .shelly-bar-widget-pill {{ color: mix(var(--shelly-bar-foreground), "
                          "var(--shelly-error), {:.2f}); }}",
                          id, step / 100.0
                      )
      );
    }

  } // namespace

  SysmonWidget::SysmonWidget(const Context& context, services::SystemMonitor::Metric metric)
      : BarWidget(context, id_of(metric)), monitor_(context.services.sysmon), metric_(metric),
        icon_(glyph_of(metric), IconSize::Inherit), value_(context.vertical()) {
    add_css_class("shelly-sysmon");
    icon_.set_halign(Gtk::Align::CENTER);
    append(icon_);
    append(value_);

    watch(std::format("widget.{}.visible", id()), [this] { sync_watch(); });
    watch(std::format("widget.{}.show_percentage", id()), [this] { refresh(); });
    keep(monitor_.signal_changed().connect([this] { refresh(); }));
    sync_watch();
    refresh();
  }

  // NFR-02: hidden widgets do not poll.
  void SysmonWidget::sync_watch() {
    const bool shown = settings().get_bool(std::format("widget.{}.visible", id()));
    if (shown && !watch_) {
      watch_ = monitor_.watch(metric_);
    } else if (!shown) {
      watch_.reset();
    }
    refresh();
  }

  void SysmonWidget::refresh() {
    // WGT-03: nothing at all when the figure cannot be read.
    set_available(monitor_.available(metric_));

    std::optional<double> percent;
    if (metric_ == Metric::Cpu) {
      percent = monitor_.cpu_percent();
      set_widget_tooltip(sysmon::cpu_tooltip(percent));
    } else {
      if (monitor_.memory()) {
        percent = monitor_.memory()->percent();
      }
      set_widget_tooltip(sysmon::ram_tooltip(monitor_.memory()));
    }

    // SYS-02: with the percentage off the glyph stands alone; the tooltip has the value.
    value_.set_visible(settings().get_bool(std::format("widget.{}.show_percentage", id())));
    value_.set_percent(percent);

    if (watch_) {
      const bool cpu = metric_ == Metric::Cpu;
      apply_tint(
          metric_,
          percent ? sysmon::tint(
                        *percent, cpu ? sysmon::kCpuActivity : sysmon::kRamActivity,
                        cpu ? sysmon::kCpuCritical : sysmon::kRamCritical
                    )
                  : 0.0
      );
    }
  }

} // namespace shelly::ui::bar
