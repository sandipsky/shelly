#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The arithmetic of the system monitor (SYS-01, docs/parity/system-monitor.md): pure,
// unit-tested from text. The service reads the files and asks the kernel; this turns the
// answers into figures.
// The GPU's own rules are in core/gpu.hpp.
//
// The CPU sample and its delta are ported from the reference's src/system/cpu_stat.cpp.
// Copyright (c) 2026 noctalia-dev, MIT licence (THIRD_PARTY_NOTICES.md).
namespace shelly::sysmon {

  // The aggregate "cpu" line of /proc/stat, reduced to what the delta needs.
  struct CpuSample {
    std::uint64_t idle = 0;  // idle + iowait
    std::uint64_t total = 0; // user + nice + system + idle + iowait + irq + softirq + steal

    bool operator==(const CpuSample&) const = default;
  };

  // Parses the first line of /proc/stat (or the whole file; only its "cpu" line counts).
  // Nothing when there is no aggregate line or it lacks the four mandatory counters.
  [[nodiscard]] std::optional<CpuSample> parse_cpu(std::string_view proc_stat);

  // Busy percentage between two samples, 0 to 100. Nothing when no time passed between
  // them, or the counters went backwards (suspend, reset): the previous value then stays.
  [[nodiscard]] std::optional<double> cpu_percent(const CpuSample& previous, const CpuSample& current);

  struct Memory {
    std::uint64_t total_kib = 0;
    std::uint64_t available_kib = 0;

    [[nodiscard]] std::uint64_t used_kib() const { return total_kib - available_kib; }
    [[nodiscard]] double percent() const;

    bool operator==(const Memory&) const = default;
  };

  // MemTotal and MemAvailable from /proc/meminfo. Nothing when either is missing or 0, or
  // available exceeds total (kernels before 3.14 have no MemAvailable).
  [[nodiscard]] std::optional<Memory> parse_meminfo(std::string_view meminfo);

  // The evictable part of the ZFS ARC in KiB, from /proc/spl/kstat/zfs/arcstats: size
  // minus c_min. The reference counts it as available, like the page cache. 0 when the
  // text has neither row.
  [[nodiscard]] std::uint64_t zfs_evictable_kib(std::string_view arcstats);

  // Adds the evictable ARC to the available memory, never beyond the total.
  [[nodiscard]] Memory with_zfs(Memory memory, std::uint64_t evictable_kib);

  // ---- Disk (DISK-10) -------------------------------------------------------------------------

  // A filesystem's size and use in bytes, as statvfs counts them.
  struct Disk {
    std::uint64_t total = 0;     // The size of the filesystem.
    std::uint64_t free = 0;      // Not in use, the part kept back for root included.
    std::uint64_t available = 0; // What the user can still fill.

    [[nodiscard]] std::uint64_t used() const { return total - free; }
    // As df counts it: what is used, of that and what the user can still fill. At 100 %
    // the user can write no more, though root still could.
    [[nodiscard]] double percent() const;

    bool operator==(const Disk&) const = default;
  };

  // From statvfs's block counts. Nothing for a filesystem of no size (a pseudo
  // filesystem) and for counts that contradict each other.
  [[nodiscard]] std::optional<Disk> disk_from_blocks(
      std::uint64_t block_size, std::uint64_t blocks, std::uint64_t free_blocks, std::uint64_t available_blocks
  );

  // ---- Temperature (SYS-05) -------------------------------------------------------------------

  // A hwmon temp<N>_input or a thermal zone's temp: thousandths of a degree Celsius.
  // Nothing for text that is no number, and for a reading outside 1 to 150 °C, which is
  // what a sensor without a value reports.
  [[nodiscard]] std::optional<double> parse_millidegrees(std::string_view text);

  // A temperature input found under /sys/class/hwmon or /sys/class/thermal.
  struct Sensor {
    std::string chip;  // The hwmon chip's name ("coretemp", "k10temp"), or the thermal zone's type.
    std::string label; // temp<N>_label ("Package id 0", "Tctl"); empty without one.
    std::string path;  // The file to read.

    bool operator==(const Sensor&) const = default;
  };

  // The sensor that stands for the CPU as a whole (SYS-05), best first: Intel's package
  // sensor, AMD's Tctl or Tdie, any other input of those chips, an ARM SoC's CPU zone,
  // the x86 package thermal zone, the ACPI thermal zone. Nothing when none of them is
  // there. Among equals the first in the list wins.
  [[nodiscard]] std::optional<std::size_t> choose_cpu_sensor(const std::vector<Sensor>& sensors);

  // ---- Text -----------------------------------------------------------------------------------

  // "23 %": whole percent, rounded as std::format rounds (12.5 -> 12, 99.5 -> 100).
  [[nodiscard]] std::string format_percent(double percent);
  // "23": the same number without the sign, for vertical bars.
  [[nodiscard]] std::string format_number(double percent);
  // "48 °C": whole degrees, rounded the same way.
  [[nodiscard]] std::string format_temperature(double celsius);
  // "48°": for vertical bars, where the sign alone tells it from a percentage.
  [[nodiscard]] std::string format_degrees(double celsius);
  // "6.2 GiB": the memory in use (RAM-02), as the tooltip counts it.
  [[nodiscard]] std::string format_used(const Memory& memory);
  // "6.2": the same number alone, for vertical bars.
  [[nodiscard]] std::string format_used_number(const Memory& memory);

  // "74.1 GiB": the space in use (DISK-02). One decimal below 100 and none from there
  // ("118 GiB"); TiB from 1024 GiB on, whole MiB below 1 GiB.
  [[nodiscard]] std::string format_disk_used(const Disk& disk);
  // "74.1": the same number alone, for vertical bars.
  [[nodiscard]] std::string format_disk_used_number(const Disk& disk);

  // The widgets' tooltips (§6.3), both values of each: "CPU 23 %, 48 °C" (the
  // temperature only where a sensor was found); "RAM 6.2 of 15.5 GiB (40 %)";
  // "Disk 74.1 of 233 GiB (33 %)", both sizes in the unit of the whole.
  // Without a value yet, just "CPU", "RAM" or "Disk".
  [[nodiscard]] std::string cpu_tooltip(std::optional<double> percent, std::optional<double> temperature = {});
  [[nodiscard]] std::string ram_tooltip(const std::optional<Memory>& memory);
  [[nodiscard]] std::string disk_tooltip(const std::optional<Disk>& disk);

  // How strongly the value tints towards the error colour, 0 to 1 (the reference's
  // sysmon threshold ramp): nothing up to `activity`, a quarter at once above it, all of
  // it from `critical` on.
  [[nodiscard]] double tint(double value, double activity, double critical);

  // The reference's thresholds (src/system/sysmon_threshold_profile.h).
  inline constexpr double kCpuActivity = 50.0;
  inline constexpr double kCpuCritical = 90.0;
  inline constexpr double kRamActivity = 60.0;
  inline constexpr double kRamCritical = 90.0;
  inline constexpr double kCpuTemperatureActivity = 60.0;
  inline constexpr double kCpuTemperatureCritical = 85.0;
  inline constexpr double kDiskActivity = 80.0;
  inline constexpr double kDiskCritical = 95.0;

} // namespace shelly::sysmon
