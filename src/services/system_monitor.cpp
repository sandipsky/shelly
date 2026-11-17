#include "services/system_monitor.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/serial_worker.hpp"

#include <fstream>
#include <glib.h>
#include <glibmm/main.h>
#include <sstream>
#include <string>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"sysmon"};

    std::optional<std::string> read_file(const char* path) {
      std::ifstream file(path);
      if (!file) {
        return std::nullopt;
      }
      std::ostringstream text;
      text << file.rdbuf();
      return text.str();
    }

  } // namespace

  // What one tick read, handed from the worker to the main loop.
  struct SystemMonitor::Reading {
    unsigned int generation = 0;
    bool wanted_cpu = false;
    bool wanted_memory = false;
    std::optional<sysmon::CpuSample> cpu;
    std::optional<sysmon::Memory> memory;
  };

  SystemMonitor::Watch::Watch(SystemMonitor& monitor, Metric metric) : monitor_(monitor), metric_(metric) {
    monitor_.add_watcher(metric_);
  }

  SystemMonitor::Watch::~Watch() { monitor_.remove_watcher(metric_); }

  SystemMonitor::SystemMonitor()
      : context_(g_main_context_ref_thread_default()), alive_(std::make_shared<bool>(true)),
        worker_(std::make_unique<SerialWorker>()) {}

  SystemMonitor::~SystemMonitor() {
    timer_.disconnect();
    alive_.reset();
    worker_.reset(); // Joins; anything it posts back finds alive_ gone.
    g_main_context_unref(context_);
  }

  std::unique_ptr<SystemMonitor::Watch> SystemMonitor::watch(Metric metric) {
    return std::unique_ptr<Watch>(new Watch(*this, metric));
  }

  bool SystemMonitor::available(Metric metric) const { return metric == Metric::Cpu ? !cpu_failed_ : !memory_failed_; }

  void SystemMonitor::add_watcher(Metric metric) {
    int& watchers = metric == Metric::Cpu ? cpu_watchers_ : memory_watchers_;
    if (watchers++ == 0) {
      // Starting again: a failed file gets another chance, and a CPU baseline from
      // before the pause would average over all of it.
      if (metric == Metric::Cpu) {
        cpu_failed_ = false;
        baseline_.reset();
        cpu_percent_.reset();
      } else {
        memory_failed_ = false;
      }
      reschedule();
      sample(); // RAM has a value at once; the CPU its baseline.
    }
  }

  void SystemMonitor::remove_watcher(Metric metric) {
    int& watchers = metric == Metric::Cpu ? cpu_watchers_ : memory_watchers_;
    if (--watchers == 0) {
      reschedule();
    }
  }

  void SystemMonitor::reschedule() {
    const bool needed = cpu_watchers_ > 0 || memory_watchers_ > 0;
    if (needed && !timer_.connected()) {
      // Whole seconds, so GLib can wake for this together with the clock (NFR-02).
      timer_ = Glib::signal_timeout().connect_seconds(
          [this] {
            sample();
            return true;
          },
          kIntervalSeconds
      );
    } else if (!needed) {
      timer_.disconnect();
      ++generation_; // A reading still on its way belongs to a stopped run.
      in_flight_ = false;
    }
  }

  void SystemMonitor::sample() {
    if (in_flight_) {
      return; // The previous read has not come back; skip this tick.
    }
    Reading request;
    request.generation = generation_;
    request.wanted_cpu = cpu_watchers_ > 0 && !cpu_failed_;
    request.wanted_memory = memory_watchers_ > 0 && !memory_failed_;
    if (!request.wanted_cpu && !request.wanted_memory) {
      return;
    }
    in_flight_ = true;
    std::weak_ptr<bool> alive = alive_;
    GMainContext* context = context_;
    worker_->post([this, request, alive, context]() mutable {
      Reading reading = request;
      if (reading.wanted_cpu) {
        if (const std::optional<std::string> text = read_file("/proc/stat")) {
          reading.cpu = sysmon::parse_cpu(*text);
        }
      }
      if (reading.wanted_memory) {
        if (const std::optional<std::string> text = read_file("/proc/meminfo")) {
          reading.memory = sysmon::parse_meminfo(*text);
          if (reading.memory) {
            // ZFS keeps its cache outside the page cache; count it as available.
            if (const std::optional<std::string> arc = read_file("/proc/spl/kstat/zfs/arcstats")) {
              reading.memory = sysmon::with_zfs(*reading.memory, sysmon::zfs_evictable_kib(*arc));
            }
          }
        }
      }
      post_to_main_context(context, [this, reading = std::move(reading), alive] {
        if (alive.expired()) {
          return;
        }
        apply(reading);
      });
    });
  }

  void SystemMonitor::apply(const Reading& reading) {
    if (reading.generation != generation_) {
      return;
    }
    in_flight_ = false;
    bool changed = false;

    if (reading.wanted_cpu && cpu_watchers_ > 0) {
      if (!reading.cpu) {
        // WGT-03: the widget renders nothing. Logged once (NFR-07).
        kLog.warning_once("cpu", "cannot read CPU usage from /proc/stat; the CPU widget stays hidden");
        cpu_failed_ = true;
        changed = true;
      } else {
        if (baseline_) {
          if (const std::optional<double> percent = sysmon::cpu_percent(*baseline_, *reading.cpu)) {
            changed = changed || percent != cpu_percent_;
            cpu_percent_ = percent;
          }
        }
        baseline_ = reading.cpu;
      }
    }

    if (reading.wanted_memory && memory_watchers_ > 0) {
      if (!reading.memory) {
        kLog.warning_once("memory", "cannot read memory usage from /proc/meminfo; the RAM widget stays hidden");
        memory_failed_ = true;
        changed = true;
      } else if (reading.memory != memory_) {
        memory_ = reading.memory;
        changed = true;
      }
    }

    if (changed) {
      signal_changed_.emit();
    }
  }

} // namespace shelly::services
