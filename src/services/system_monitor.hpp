#pragma once

#include "core/gpu.hpp"
#include "core/sysmon.hpp"

#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <sigc++/signal.h>

using GMainContext = struct _GMainContext;

namespace shelly {
  class SerialWorker;
}

namespace shelly::services {

  // The figures of the CPU, RAM, GPU and Disk widgets (SYS-01, SYS-05, GPU-10 to GPU-13,
  // DISK-10; docs/parity/system-monitor.md).
  //
  // Samples every 2 seconds, as the reference does, and the disk every 10, but only what
  // somebody watches: with no CPU watcher neither /proc/stat nor the CPU's temperature
  // is read, with no RAM watcher /proc/meminfo is not, with no GPU watcher no card is
  // looked at, with no Disk watcher the root filesystem is not asked, and with none of
  // them there is no timer at all (NFR-02). Files, NVML and the filesystem are read on
  // a worker thread; the figures are kept and announced on the main loop (NFR-01).
  class SystemMonitor {
  public:
    enum class Metric { Cpu, Memory, Gpu, Disk };

    // What the GPU widget shows.
    struct Gpu {
      std::optional<gpu::Kind> kind; // The kind of the card being read; nothing before the first look.
      bool has_both = false;         // The machine has an integrated and a discrete card.
      bool can_usage = false;        // What this card reports at all (GPU-05).
      bool can_temperature = false;
      bool asleep = false; // Powered down, and left that way (GPU-12).
      std::optional<double> usage;
      std::optional<double> temperature;

      bool operator==(const Gpu&) const = default;
    };

    // A watcher's registration. Destroying it ends the watch.
    class Watch {
    public:
      ~Watch();
      Watch(const Watch&) = delete;
      Watch& operator=(const Watch&) = delete;

    private:
      friend class SystemMonitor;
      Watch(SystemMonitor& monitor, Metric metric);

      SystemMonitor& monitor_;
      Metric metric_;
    };

    static constexpr unsigned int kIntervalSeconds = 2;
    // The disk fills slowly: it is asked at every fifth sample, the reference's 10 s.
    static constexpr unsigned int kDiskEverySamples = 5;

    SystemMonitor();
    ~SystemMonitor();
    SystemMonitor(const SystemMonitor&) = delete;
    SystemMonitor& operator=(const SystemMonitor&) = delete;

    // Starts sampling `metric` until the returned Watch is destroyed.
    [[nodiscard]] std::unique_ptr<Watch> watch(Metric metric);

    // GPU-03: which card the GPU figures are of, where the machine has both kinds.
    void set_gpu(gpu::Kind wanted);

    // Nothing until the first value: for the CPU a delta needs two samples.
    [[nodiscard]] std::optional<double> cpu_percent() const { return cpu_percent_; }
    // Nothing on a machine without a CPU temperature sensor (SYS-05).
    [[nodiscard]] std::optional<double> cpu_temperature() const { return cpu_temperature_; }
    [[nodiscard]] const std::optional<sysmon::Memory>& memory() const { return memory_; }
    [[nodiscard]] const Gpu& gpu() const { return gpu_; }
    // The root filesystem (DISK-10).
    [[nodiscard]] const std::optional<sysmon::Disk>& disk() const { return disk_; }

    // False once the metric cannot be read (WGT-03): its file for the CPU and RAM, no
    // card, or none that reports anything, for the GPU, a root filesystem that gives no
    // answer for the disk. Tried again the next time sampling starts.
    [[nodiscard]] bool available(Metric metric) const;

    // A value or the availability changed.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    struct Reading;
    struct Sources;

    [[nodiscard]] int& watchers(Metric metric);
    void add_watcher(Metric metric);
    void remove_watcher(Metric metric);
    void reschedule();
    void sample();
    void apply(const Reading& reading);

    int cpu_watchers_ = 0;
    int memory_watchers_ = 0;
    int gpu_watchers_ = 0;
    int disk_watchers_ = 0;
    bool cpu_failed_ = false;
    bool memory_failed_ = false;
    bool gpu_failed_ = false;
    bool disk_failed_ = false;
    unsigned int disk_wait_ = 0; // Samples to let pass before the disk is asked again.
    bool in_flight_ = false;
    bool look_ = true;            // The next sample looks for the sensors and cards first.
    bool gpu_restart_ = true;     // The next sample forgets what it knew of the card.
    unsigned int generation_ = 0; // Bumped when sampling stops: late readings are dropped.
    unsigned int gpu_epoch_ = 0;  // Bumped when the wanted card changes: late GPU figures are dropped.
    gpu::Kind gpu_wanted_ = gpu::Kind::Discrete;

    std::optional<sysmon::CpuSample> baseline_;
    std::optional<double> cpu_percent_;
    std::optional<double> cpu_temperature_;
    std::optional<sysmon::Memory> memory_;
    Gpu gpu_;
    std::optional<sysmon::Disk> disk_;

    sigc::connection timer_;
    sigc::signal<void()> signal_changed_;
    GMainContext* context_;
    std::shared_ptr<bool> alive_;
    std::shared_ptr<Sources> sources_; // The worker thread's own.
    std::unique_ptr<SerialWorker> worker_;
  };

} // namespace shelly::services
