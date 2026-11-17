#pragma once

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

  // CPU usage and memory for the CPU and RAM widgets (SYS-01;
  // docs/parity/system-monitor.md).
  //
  // Samples every 2 seconds, as the reference does, but only what somebody watches:
  // with no CPU watcher /proc/stat is not read, with no RAM watcher /proc/meminfo is not,
  // and with neither there is no timer at all (NFR-02). The files are read on a worker
  // thread; the figures are kept and announced on the main loop (NFR-01).
  class SystemMonitor {
  public:
    enum class Metric { Cpu, Memory };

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

    SystemMonitor();
    ~SystemMonitor();
    SystemMonitor(const SystemMonitor&) = delete;
    SystemMonitor& operator=(const SystemMonitor&) = delete;

    // Starts sampling `metric` until the returned Watch is destroyed.
    [[nodiscard]] std::unique_ptr<Watch> watch(Metric metric);

    // Nothing until the first value: for the CPU a delta needs two samples.
    [[nodiscard]] std::optional<double> cpu_percent() const { return cpu_percent_; }
    [[nodiscard]] const std::optional<sysmon::Memory>& memory() const { return memory_; }

    // False once the metric's file could not be read (WGT-03). Tried again the next
    // time sampling starts.
    [[nodiscard]] bool available(Metric metric) const;

    // A value or the availability changed.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    struct Reading;

    void add_watcher(Metric metric);
    void remove_watcher(Metric metric);
    void reschedule();
    void sample();
    void apply(const Reading& reading);

    int cpu_watchers_ = 0;
    int memory_watchers_ = 0;
    bool cpu_failed_ = false;
    bool memory_failed_ = false;
    bool in_flight_ = false;
    unsigned int generation_ = 0; // Bumped when sampling stops: late readings are dropped.

    std::optional<sysmon::CpuSample> baseline_;
    std::optional<double> cpu_percent_;
    std::optional<sysmon::Memory> memory_;

    sigc::connection timer_;
    sigc::signal<void()> signal_changed_;
    GMainContext* context_;
    std::shared_ptr<bool> alive_;
    std::unique_ptr<SerialWorker> worker_;
  };

} // namespace shelly::services
