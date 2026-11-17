#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// The arithmetic of the system monitor (SYS-01, docs/parity/system-monitor.md): pure,
// unit-tested from text. The service reads the files; this turns their text into figures.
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

  // "23 %": whole percent, rounded as std::format rounds (12.5 -> 12, 99.5 -> 100).
  [[nodiscard]] std::string format_percent(double percent);
  // "23": the same number without the sign, for vertical bars.
  [[nodiscard]] std::string format_number(double percent);

  // The widgets' tooltips (§6.3): "CPU 23 %"; "RAM 6.2 of 15.5 GiB (40 %)".
  // Without a value yet, just "CPU" or "RAM".
  [[nodiscard]] std::string cpu_tooltip(std::optional<double> percent);
  [[nodiscard]] std::string ram_tooltip(const std::optional<Memory>& memory);

  // How strongly the value tints towards the error colour, 0 to 1 (the reference's
  // sysmon threshold ramp): nothing up to `activity`, a quarter at once above it, all of
  // it from `critical` on.
  [[nodiscard]] double tint(double value, double activity, double critical);

  // The reference's thresholds (src/system/sysmon_threshold_profile.h).
  inline constexpr double kCpuActivity = 50.0;
  inline constexpr double kCpuCritical = 90.0;
  inline constexpr double kRamActivity = 60.0;
  inline constexpr double kRamCritical = 90.0;

} // namespace shelly::sysmon
