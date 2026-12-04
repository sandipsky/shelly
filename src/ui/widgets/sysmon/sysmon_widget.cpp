#include "ui/widgets/sysmon/sysmon_widget.hpp"

#include "core/gpu.hpp"
#include "core/sysmon.hpp"
#include "ui/components/stylesheet.hpp"

#include <cmath>
#include <format>
#include <map>
#include <string>

namespace shelly::ui::bar {

  namespace {

    using Metric = services::SystemMonitor::Metric;

    const char* id_of(Metric metric) {
      switch (metric) {
      case Metric::Cpu:
        return "cpu";
      case Metric::Memory:
        return "ram";
      case Metric::Gpu:
        return "gpu";
      case Metric::Disk:
        break;
      }
      return "disk";
    }

    // SYS-07, as in the widget editor.
    glyphs::Glyph glyph_of(Metric metric) {
      switch (metric) {
      case Metric::Cpu:
        return glyphs::glyph("cpu");
      case Metric::Memory:
        return glyphs::glyph("memory");
      case Metric::Gpu:
        return glyphs::glyph("gpu");
      case Metric::Disk:
        break;
      }
      return glyphs::glyph("database");
    }

    // RAM and Disk show how full something is; CPU and GPU how busy and how warm.
    bool is_fill(Metric metric) { return metric == Metric::Memory || metric == Metric::Disk; }

    // The two values of widget.<id>.value (CPU-02, RAM-02, GPU-02, DISK-02): the one a
    // widget starts with, and the one a click switches to.
    const char* first_value(Metric metric) { return is_fill(metric) ? "percentage" : "usage"; }
    const char* second_value(Metric metric) { return is_fill(metric) ? "used" : "temperature"; }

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
    watch(std::format("widget.{}.value", id()), [this] { refresh(); });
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

  bool SysmonWidget::wants_second() const {
    return settings().get_string(std::format("widget.{}.value", id())) == second_value(metric_);
  }

  SysmonWidget::Shown SysmonWidget::shown() const {
    const bool vertical = on_vertical_bar();
    const bool second = wants_second();
    // D125: on a vertical bar the number alone; a temperature keeps its degree sign,
    // which is what tells it from a percentage there.
    const auto percent_text = [vertical](double percent) {
      return vertical ? sysmon::format_number(percent) : sysmon::format_percent(percent);
    };
    const auto temperature_text = [vertical](double celsius) {
      return vertical ? sysmon::format_degrees(celsius) : sysmon::format_temperature(celsius);
    };
    Shown out;

    switch (metric_) {
    case Metric::Cpu: {
      const std::optional<double> percent = monitor_.cpu_percent();
      const std::optional<double> temperature = monitor_.cpu_temperature();
      out.tooltip = sysmon::cpu_tooltip(percent, temperature);
      out.can_switch = temperature.has_value();
      if (second && temperature) {
        out.text = temperature_text(*temperature);
        out.tint = sysmon::tint(*temperature, sysmon::kCpuTemperatureActivity, sysmon::kCpuTemperatureCritical);
      } else if (percent) {
        // SYS-06: also what a machine without a temperature sensor shows.
        out.text = percent_text(*percent);
        out.tint = sysmon::tint(*percent, sysmon::kCpuActivity, sysmon::kCpuCritical);
      }
      break;
    }

    case Metric::Memory: {
      const std::optional<sysmon::Memory>& memory = monitor_.memory();
      out.tooltip = sysmon::ram_tooltip(memory);
      out.can_switch = true;
      if (memory) {
        if (second) {
          out.text = vertical ? sysmon::format_used_number(*memory) : sysmon::format_used(*memory);
        } else {
          out.text = percent_text(memory->percent());
        }
        // Low memory is low memory, however it is written.
        out.tint = sysmon::tint(memory->percent(), sysmon::kRamActivity, sysmon::kRamCritical);
      }
      break;
    }

    case Metric::Gpu: {
      const services::SystemMonitor::Gpu& gpu = monitor_.gpu();
      // GPU-06: the kind is named only where there are two to tell apart.
      out.tooltip = gpu::tooltip(gpu.has_both ? gpu.kind : std::nullopt, gpu.asleep, gpu.usage, gpu.temperature);
      out.can_switch = gpu.can_usage && gpu.can_temperature;
      if (gpu.can_temperature && (second || !gpu.can_usage)) {
        if (gpu.temperature) {
          out.text = temperature_text(*gpu.temperature);
          out.tint = sysmon::tint(*gpu.temperature, gpu::kTemperatureActivity, gpu::kTemperatureCritical);
        } else if (gpu.asleep) {
          out.text = "–"; // GPU-12: asleep, so not measured.
        }
      } else if (gpu.usage) {
        out.text = percent_text(*gpu.usage);
        out.tint = sysmon::tint(*gpu.usage, gpu::kUsageActivity, gpu::kUsageCritical);
      }
      break;
    }

    case Metric::Disk: {
      const std::optional<sysmon::Disk>& disk = monitor_.disk();
      out.tooltip = sysmon::disk_tooltip(disk);
      out.can_switch = true;
      if (disk) {
        if (second) {
          out.text = vertical ? sysmon::format_disk_used_number(*disk) : sysmon::format_disk_used(*disk);
        } else {
          out.text = percent_text(disk->percent());
        }
        // A full disk is a full disk, however it is written.
        out.tint = sysmon::tint(disk->percent(), sysmon::kDiskActivity, sysmon::kDiskCritical);
      }
      break;
    }
    }
    return out;
  }

  // SYS-03, DS-44: a click shows the other value. Stored, so it lasts and shows on every
  // bar and in Settings.
  void SysmonWidget::primary_click() {
    // Nothing to switch while the value is hidden, or where there is no other value.
    if (!settings().get_bool(std::format("widget.{}.show_percentage", id())) || !shown().can_switch) {
      return;
    }
    services().config.set(
        std::format("widget.{}.value", id()), std::string{wants_second() ? first_value(metric_) : second_value(metric_)}
    );
  }

  void SysmonWidget::refresh() {
    // WGT-03: nothing at all when the figure cannot be read.
    set_available(monitor_.available(metric_));

    const Shown now = shown();
    set_widget_tooltip(now.tooltip);
    // SYS-02: with the value off the glyph stands alone; the tooltip has both values.
    value_.set_visible(settings().get_bool(std::format("widget.{}.show_percentage", id())));
    value_.set_value(now.text);

    if (watch_) {
      apply_tint(metric_, now.tint);
    }
  }

} // namespace shelly::ui::bar
