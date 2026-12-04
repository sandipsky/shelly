#include "services/system_monitor.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/serial_worker.hpp"
#include "services/drm_clients.hpp"
#include "services/nvml.hpp"
#include "services/sysmon_probe.hpp"

#include <algorithm>
#include <charconv>
#include <glib.h>
#include <glibmm/main.h>
#include <string>
#include <vector>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"sysmon"};

    using sysmon_probe::read_text;

    // A file that holds one whole number, such as a busy percentage.
    std::optional<std::uint64_t> read_number(const std::string& path) {
      const std::optional<std::string> text = read_text(path);
      if (!text) {
        return std::nullopt;
      }
      const std::size_t last = text->find_last_not_of(" \t\r\n");
      const std::size_t length = last == std::string::npos ? 0 : last + 1;
      std::uint64_t value = 0;
      const auto [end, error] = std::from_chars(text->data(), text->data() + length, value);
      if (error != std::errc{} || end != text->data() + length || length == 0) {
        return std::nullopt;
      }
      return value;
    }

    std::optional<double> read_temperature(const std::string& path) {
      const std::optional<std::string> text = read_text(path);
      return text ? sysmon::parse_millidegrees(*text) : std::nullopt;
    }

  } // namespace

  // What one tick read, handed from the worker to the main loop.
  struct SystemMonitor::Reading {
    unsigned int generation = 0;
    unsigned int gpu_epoch = 0;
    bool wanted_cpu = false;
    bool wanted_memory = false;
    bool wanted_gpu = false;
    bool wanted_disk = false;
    bool look = false;        // Look for the sensors and cards again first.
    bool gpu_restart = false; // Forget what was known of the card.
    gpu::Kind gpu_wanted = gpu::Kind::Discrete;

    std::optional<sysmon::CpuSample> cpu;
    std::optional<double> cpu_temperature;
    std::optional<sysmon::Memory> memory;
    bool gpu_found = false;   // There is a card to read.
    bool nvml_failed = false; // The card is NVIDIA's and its library would not answer.
    bool untold = false;      // The card is Intel's and the kernel keeps no engine time for it.
    Gpu gpu;
    std::optional<sysmon::Disk> disk;
  };

  // Where the figures are, and what is remembered of the card between ticks. Touched by
  // the worker thread only.
  struct SystemMonitor::Sources {
    static constexpr int kUntoldSamples = 3;

    bool looked = false;
    sysmon_probe::Probe probe;

    gpu::Choice choice;
    bool may_sleep = false; // GPU-12: the card may power down, so it is read with care.
    bool was_asleep = false;
    bool awaiting_usage = false;
    std::optional<std::int64_t> last_read_ms;
    DrmClients clients;
    std::optional<gpu::EngineSample> engines; // The clients' engine time at the last reading.
    int untold_samples = 0;                   // Samples in a row in which no client was told its engine time.
    bool untold = false;                      // GPU-11: the kernel tells the clients none, so there is no usage.
    std::optional<double> usage;
    std::optional<double> temperature;
    Nvml nvml;
    bool nvml_failed = false;

    void look() {
      probe = sysmon_probe::probe();
      looked = true;
    }

    void choose(gpu::Kind wanted) {
      nvml.close();
      nvml_failed = false;
      was_asleep = false;
      awaiting_usage = false;
      last_read_ms.reset();
      clients.reset();
      engines.reset();
      untold_samples = 0;
      untold = false;
      usage.reset();
      temperature.reset();

      std::vector<gpu::Kind> kinds;
      for (const sysmon_probe::GpuSource& source : probe.gpus) {
        kinds.push_back(source.kind);
      }
      choice = gpu::choose(kinds, wanted);
      may_sleep = false;
      if (!choice.card) {
        return;
      }
      // Only a discrete card is worth this care: it is the one that powers down for
      // long, and the one that costs most awake. An integrated card is awake whenever
      // the screen is on.
      const sysmon_probe::GpuSource& source = probe.gpus[*choice.card];
      if (source.kind == gpu::Kind::Discrete) {
        may_sleep = gpu::may_sleep(read_text(source.device + "/power/control").value_or(std::string{}));
        if (may_sleep && source.nvml) {
          may_sleep = gpu::nvidia_may_sleep(
              read_text("/proc/driver/nvidia/gpus/" + source.card.address + "/power").value_or(std::string{})
          );
        }
      }
    }

    // The card's own figures, read now. Only for a card that is awake.
    void read_card(const sysmon_probe::GpuSource& source, std::int64_t now_ms) {
      last_read_ms = now_ms;
      if (source.nvml) {
        if (!nvml_failed && nvml.open(source.card.address)) {
          if (const std::optional<Nvml::Reading> reading = nvml.read()) {
            usage = reading->usage ? reading->usage : usage;
            temperature = reading->temperature ? reading->temperature : temperature;
          }
        } else {
          nvml_failed = true;
        }
        return;
      }
      if (!source.busy_percent.empty()) {
        if (const std::optional<std::uint64_t> busy = read_number(source.busy_percent)) {
          usage = static_cast<double>(std::min<std::uint64_t>(*busy, 100));
        }
      } else if (source.clients && !untold) {
        // GPU-11: what its clients kept busy since the last look.
        gpu::EngineSample current = clients.sample(source.nodes, now_ms);
        if (!current.told) {
          // One such sample can be a driver's bad moment. After three it is how this
          // kernel is, and for good: a figure that came and went with the card's clients
          // would be worse than none.
          engines.reset();
          if (++untold_samples >= kUntoldSamples) {
            untold = true;
            usage.reset();
          }
        } else {
          untold_samples = 0;
          if (engines) {
            if (const std::optional<double> busy = gpu::engine_percent(*engines, current)) {
              usage = busy;
            }
          }
          engines = std::move(current);
        }
        awaiting_usage = !usage && !untold;
      }
      if (const std::string file = probe.temperature_file(source); !file.empty()) {
        if (const std::optional<double> celsius = read_temperature(file)) {
          temperature = celsius;
        }
      }
    }

    void read_gpu(Reading& reading) {
      reading.gpu_found = choice.card.has_value();
      if (!choice.card) {
        return;
      }
      const sysmon_probe::GpuSource& source = probe.gpus[*choice.card];
      const std::int64_t now_ms = g_get_monotonic_time() / 1000;
      // This file is the kernel's own note; reading it does not wake the card.
      const bool asleep = gpu::asleep(read_text(source.device + "/power/runtime_status").value_or(std::string{}));
      if (asleep) {
        // GPU-12: left alone. What it showed while awake is no longer true.
        nvml.close();
        engines.reset();
        awaiting_usage = false;
        usage.reset();
        temperature.reset();
      } else if (gpu::due({may_sleep, asleep, was_asleep, awaiting_usage, usage, last_read_ms, now_ms})) {
        read_card(source, now_ms);
        // An open session could hold a card awake that would power down without it.
        if (may_sleep && !(usage && *usage >= 0.5)) {
          nvml.close();
        }
      }
      was_asleep = asleep;

      reading.nvml_failed = nvml_failed;
      reading.untold = untold;
      reading.gpu.kind = source.kind;
      reading.gpu.has_both = choice.has_both();
      reading.gpu.can_usage = source.has_usage() && !nvml_failed && !untold;
      reading.gpu.can_temperature = probe.has_temperature(source) && !nvml_failed;
      reading.gpu.asleep = asleep;
      // A sleeping card does no work; its temperature is not known.
      reading.gpu.usage = asleep && reading.gpu.can_usage ? std::optional<double>{0.0} : usage;
      reading.gpu.temperature = temperature;
    }
  };

  SystemMonitor::Watch::Watch(SystemMonitor& monitor, Metric metric) : monitor_(monitor), metric_(metric) {
    monitor_.add_watcher(metric_);
  }

  SystemMonitor::Watch::~Watch() { monitor_.remove_watcher(metric_); }

  SystemMonitor::SystemMonitor()
      : context_(g_main_context_ref_thread_default()), alive_(std::make_shared<bool>(true)),
        sources_(std::make_shared<Sources>()), worker_(std::make_unique<SerialWorker>()) {}

  SystemMonitor::~SystemMonitor() {
    timer_.disconnect();
    alive_.reset();
    worker_.reset(); // Joins; anything it posts back finds alive_ gone.
    g_main_context_unref(context_);
  }

  std::unique_ptr<SystemMonitor::Watch> SystemMonitor::watch(Metric metric) {
    return std::unique_ptr<Watch>(new Watch(*this, metric));
  }

  bool SystemMonitor::available(Metric metric) const {
    switch (metric) {
    case Metric::Cpu:
      return !cpu_failed_;
    case Metric::Memory:
      return !memory_failed_;
    case Metric::Gpu:
      return !gpu_failed_;
    case Metric::Disk:
      return !disk_failed_;
    }
    return false;
  }

  int& SystemMonitor::watchers(Metric metric) {
    switch (metric) {
    case Metric::Cpu:
      return cpu_watchers_;
    case Metric::Memory:
      return memory_watchers_;
    case Metric::Gpu:
      return gpu_watchers_;
    case Metric::Disk:
      break;
    }
    return disk_watchers_;
  }

  void SystemMonitor::set_gpu(gpu::Kind wanted) {
    if (wanted == gpu_wanted_) {
      return;
    }
    gpu_wanted_ = wanted;
    // The other card's figures are not this one's.
    ++gpu_epoch_;
    gpu_restart_ = true;
    gpu_failed_ = false;
    gpu_ = Gpu{};
    signal_changed_.emit();
    if (gpu_watchers_ > 0) {
      sample(); // When a read is on its way, apply() asks again.
    }
  }

  void SystemMonitor::add_watcher(Metric metric) {
    if (watchers(metric)++ == 0) {
      // Starting again: a failed source gets another chance, and a CPU baseline from
      // before the pause would average over all of it.
      switch (metric) {
      case Metric::Cpu:
        cpu_failed_ = false;
        baseline_.reset();
        cpu_percent_.reset();
        cpu_temperature_.reset();
        look_ = true; // A sensor may have come or gone with a kernel module.
        break;
      case Metric::Memory:
        memory_failed_ = false;
        break;
      case Metric::Gpu:
        gpu_failed_ = false;
        gpu_ = Gpu{};
        look_ = true;
        gpu_restart_ = true;
        break;
      case Metric::Disk:
        disk_failed_ = false;
        disk_wait_ = 0; // A value at once.
        break;
      }
      reschedule();
      sample(); // RAM and the disk have a value at once; the CPU and an Intel card their baseline.
    }
  }

  void SystemMonitor::remove_watcher(Metric metric) {
    if (--watchers(metric) == 0) {
      if (metric == Metric::Gpu) {
        // Nobody looks: end the session with the card's driver, on the worker's thread.
        worker_->post([sources = sources_] { sources->nvml.close(); });
      }
      reschedule();
    }
  }

  void SystemMonitor::reschedule() {
    const bool needed = cpu_watchers_ > 0 || memory_watchers_ > 0 || gpu_watchers_ > 0 || disk_watchers_ > 0;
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
    request.gpu_epoch = gpu_epoch_;
    request.wanted_cpu = cpu_watchers_ > 0 && !cpu_failed_;
    request.wanted_memory = memory_watchers_ > 0 && !memory_failed_;
    request.wanted_gpu = gpu_watchers_ > 0 && !gpu_failed_;
    if (disk_watchers_ > 0 && !disk_failed_) {
      request.wanted_disk = disk_wait_ == 0;
      disk_wait_ = request.wanted_disk ? kDiskEverySamples - 1 : disk_wait_ - 1;
    }
    if (!request.wanted_cpu && !request.wanted_memory && !request.wanted_gpu && !request.wanted_disk) {
      return;
    }
    request.look = look_ && (request.wanted_cpu || request.wanted_gpu);
    request.gpu_restart = gpu_restart_ && request.wanted_gpu;
    request.gpu_wanted = gpu_wanted_;
    look_ = look_ && !request.look;
    gpu_restart_ = gpu_restart_ && !request.gpu_restart;

    in_flight_ = true;
    std::weak_ptr<bool> alive = alive_;
    GMainContext* context = context_;
    worker_->post([this, request, alive, context, sources = sources_]() mutable {
      Reading reading = request;
      const bool looked = (reading.wanted_cpu || reading.wanted_gpu) && (reading.look || !sources->looked);
      if (looked) {
        sources->look();
      }
      if (reading.wanted_cpu) {
        if (const std::optional<std::string> text = read_text("/proc/stat")) {
          reading.cpu = sysmon::parse_cpu(*text);
        }
        if (sources->probe.cpu_sensor) {
          reading.cpu_temperature = read_temperature(*sources->probe.cpu_sensor); // SYS-05
        }
      }
      if (reading.wanted_memory) {
        if (const std::optional<std::string> text = read_text("/proc/meminfo")) {
          reading.memory = sysmon::parse_meminfo(*text);
          if (reading.memory) {
            // ZFS keeps its cache outside the page cache; count it as available.
            if (const std::optional<std::string> arc = read_text("/proc/spl/kstat/zfs/arcstats")) {
              reading.memory = sysmon::with_zfs(*reading.memory, sysmon::zfs_evictable_kib(*arc));
            }
          }
        }
      }
      if (reading.wanted_gpu) {
        if (looked || reading.gpu_restart) {
          sources->choose(reading.gpu_wanted);
        }
        sources->read_gpu(reading);
      }
      if (reading.wanted_disk) {
        reading.disk = sysmon_probe::read_disk(); // DISK-10: the root filesystem, and no other.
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
        // A read that fails keeps the last temperature, as a failed usage does.
        if (reading.cpu_temperature && reading.cpu_temperature != cpu_temperature_) {
          cpu_temperature_ = reading.cpu_temperature;
          changed = true;
        }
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

    if (reading.wanted_gpu && gpu_watchers_ > 0 && reading.gpu_epoch == gpu_epoch_) {
      if (reading.nvml_failed) {
        kLog.warning_once(
            "nvml", "cannot read the NVIDIA card: its library (libnvidia-ml.so.1) is missing or does not answer"
        );
      }
      if (reading.untold) {
        kLog.warning_once(
            "engines", "the kernel reports no engine time for the Intel card's clients; the GPU widget shows no usage"
        );
      }
      if (!reading.gpu_found || (!reading.gpu.can_usage && !reading.gpu.can_temperature)) {
        // WGT-03, GPU-13.
        kLog.warning_once(
            "gpu",
            reading.gpu_found ? "the graphics card reports neither usage nor temperature; the GPU widget "
                                "stays hidden"
                              : "no graphics card found; the GPU widget stays hidden"
        );
        gpu_failed_ = true;
        changed = true;
      }
      if (reading.gpu != gpu_) {
        gpu_ = reading.gpu;
        changed = true;
      }
    }

    if (reading.wanted_disk && disk_watchers_ > 0) {
      if (!reading.disk) {
        kLog.warning_once("disk", "cannot read the size of the root filesystem; the Disk widget stays hidden");
        disk_failed_ = true;
        changed = true;
      } else if (reading.disk != disk_) {
        disk_ = reading.disk;
        changed = true;
      }
    }

    if (changed) {
      signal_changed_.emit();
    }
    if (gpu_restart_ && gpu_watchers_ > 0) {
      sample(); // The wanted card changed while this read was on its way.
    }
  }

} // namespace shelly::services
