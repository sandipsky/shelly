#include "core/sysmon.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <vector>

namespace shelly::sysmon {

  namespace {

    std::string_view trim(std::string_view text) {
      const std::size_t first = text.find_first_not_of(" \t\r");
      if (first == std::string_view::npos) {
        return {};
      }
      return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
    }

    // Calls `line` for each line of `text` until it returns false.
    template <typename Function> void for_each_line(std::string_view text, Function line) {
      while (!text.empty()) {
        const std::size_t end = text.find('\n');
        if (!line(text.substr(0, end))) {
          return;
        }
        if (end == std::string_view::npos) {
          return;
        }
        text.remove_prefix(end + 1);
      }
    }

    std::vector<std::string_view> words(std::string_view text) {
      std::vector<std::string_view> out;
      while (true) {
        const std::size_t start = text.find_first_not_of(" \t\r");
        if (start == std::string_view::npos) {
          return out;
        }
        text.remove_prefix(start);
        const std::size_t end = text.find_first_of(" \t\r");
        out.push_back(text.substr(0, end));
        if (end == std::string_view::npos) {
          return out;
        }
        text.remove_prefix(end);
      }
    }

    std::optional<std::uint64_t> number(std::string_view text) {
      std::uint64_t value = 0;
      const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
      if (error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
      }
      return value;
    }

  } // namespace

  std::optional<CpuSample> parse_cpu(std::string_view proc_stat) {
    std::optional<CpuSample> sample;
    for_each_line(proc_stat, [&sample](std::string_view line) {
      const std::vector<std::string_view> fields = words(line);
      // The aggregate row only; "cpu0" and the like are single cores.
      if (fields.empty() || fields[0] != "cpu") {
        return true;
      }
      // user nice system idle are mandatory; iowait irq softirq steal count as 0 on old
      // kernels. guest and guest_nice are already part of user and nice.
      if (fields.size() < 5) {
        return false;
      }
      std::uint64_t value[8] = {};
      for (std::size_t i = 0; i < 8 && i + 1 < fields.size(); ++i) {
        const std::optional<std::uint64_t> parsed = number(fields[i + 1]);
        if (!parsed) {
          return false;
        }
        value[i] = *parsed;
      }
      const auto [user, nice, system, idle, iowait, irq, softirq, steal] = value;
      sample = CpuSample{idle + iowait, user + nice + system + idle + iowait + irq + softirq + steal};
      return false;
    });
    return sample;
  }

  std::optional<double> cpu_percent(const CpuSample& previous, const CpuSample& current) {
    if (current.total <= previous.total) {
      return std::nullopt;
    }
    const std::uint64_t idle = current.idle >= previous.idle ? current.idle - previous.idle : 0;
    const auto total = static_cast<double>(current.total - previous.total);
    return std::clamp(100.0 * (1.0 - static_cast<double>(idle) / total), 0.0, 100.0);
  }

  double Memory::percent() const {
    return total_kib == 0 ? 0.0 : 100.0 * static_cast<double>(used_kib()) / static_cast<double>(total_kib);
  }

  std::optional<Memory> parse_meminfo(std::string_view meminfo) {
    std::optional<std::uint64_t> total;
    std::optional<std::uint64_t> available;
    // Line by line: rows after SwapFree have no unit, so the reference's triples would
    // not survive reading further.
    for_each_line(meminfo, [&](std::string_view line) {
      const std::vector<std::string_view> fields = words(line);
      if (fields.size() >= 2) {
        if (fields[0] == "MemTotal:") {
          total = number(fields[1]);
        } else if (fields[0] == "MemAvailable:") {
          available = number(fields[1]);
        }
      }
      return !(total && available);
    });
    if (!total || !available || *total == 0 || *available == 0 || *available > *total) {
      return std::nullopt;
    }
    return Memory{*total, *available};
  }

  std::uint64_t zfs_evictable_kib(std::string_view arcstats) {
    std::optional<std::uint64_t> size;
    std::optional<std::uint64_t> minimum;
    for_each_line(arcstats, [&](std::string_view line) {
      // name type value, in bytes.
      const std::vector<std::string_view> fields = words(trim(line));
      if (fields.size() == 3) {
        if (fields[0] == "size") {
          size = number(fields[2]);
        } else if (fields[0] == "c_min") {
          minimum = number(fields[2]);
        }
      }
      return !(size && minimum);
    });
    if (!size || !minimum || *size <= *minimum) {
      return 0;
    }
    return (*size - *minimum) / 1024;
  }

  Memory with_zfs(Memory memory, std::uint64_t evictable_kib) {
    memory.available_kib = std::min(memory.available_kib + evictable_kib, memory.total_kib);
    return memory;
  }

  std::optional<double> parse_millidegrees(std::string_view text) {
    text = trim(text);
    if (const std::size_t end = text.find('\n'); end != std::string_view::npos) {
      text = trim(text.substr(0, end));
    }
    long value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() || text.empty()) {
      return std::nullopt;
    }
    const double celsius = static_cast<double>(value) / 1000.0;
    if (celsius < 1.0 || celsius > 150.0) {
      return std::nullopt;
    }
    return celsius;
  }

  std::optional<std::size_t> choose_cpu_sensor(const std::vector<Sensor>& sensors) {
    // Lower is better; -1 is no CPU sensor at all.
    const auto rank = [](const Sensor& sensor) {
      const std::string_view chip = sensor.chip;
      const std::string_view label = sensor.label;
      if (chip == "coretemp") {
        return label.starts_with("Package id") ? 0 : 4;
      }
      if (chip == "k10temp" || chip == "zenpower") {
        return label == "Tctl" ? 1 : (label == "Tdie" ? 2 : 4);
      }
      if (chip == "cpu_thermal" || chip == "cpu-thermal" || chip == "soc_thermal" || chip == "soc-thermal") {
        return 5;
      }
      if (chip == "x86_pkg_temp") {
        return 6;
      }
      if (chip == "acpitz") {
        return 7;
      }
      return -1;
    };
    std::optional<std::size_t> best;
    int best_rank = 0;
    for (std::size_t i = 0; i < sensors.size(); ++i) {
      const int here = rank(sensors[i]);
      if (here >= 0 && (!best || here < best_rank)) {
        best = i;
        best_rank = here;
      }
    }
    return best;
  }

  // std::format rounds correctly and is independent of the locale, unlike printf under
  // a locale GTK set from the environment.
  std::string format_number(double percent) { return std::format("{:.0f}", std::clamp(percent, 0.0, 100.0)); }

  std::string format_percent(double percent) { return format_number(percent) + " %"; }

  std::string format_temperature(double celsius) { return std::format("{:.0f} °C", celsius); }

  std::string format_degrees(double celsius) { return std::format("{:.0f}°", celsius); }

  // MiB by integer division, then GiB with one decimal, as the reference formats it.
  std::string format_used_number(const Memory& memory) {
    return std::format("{:.1f}", static_cast<double>(memory.used_kib() / 1024) / 1024.0);
  }

  std::string format_used(const Memory& memory) { return format_used_number(memory) + " GiB"; }

  namespace {

    struct Unit {
      double bytes;
      const char* name;
      bool decimal; // Whether a short number gets one decimal.
    };

    // The unit a size of this many bytes reads best in.
    Unit unit_for(std::uint64_t bytes) {
      constexpr double kMib = 1024.0 * 1024.0;
      const double size = static_cast<double>(bytes);
      if (size >= kMib * 1024.0 * 1024.0) {
        return {kMib * 1024.0 * 1024.0, "TiB", true};
      }
      if (size >= kMib * 1024.0) {
        return {kMib * 1024.0, "GiB", true};
      }
      return {kMib, "MiB", false};
    }

    // "74.1", "118": one decimal while the number is short.
    std::string in_unit(std::uint64_t bytes, const Unit& unit) {
      const double value = static_cast<double>(bytes) / unit.bytes;
      return unit.decimal && value < 99.95 ? std::format("{:.1f}", value) : std::format("{:.0f}", value);
    }

  } // namespace

  double Disk::percent() const {
    const std::uint64_t reachable = used() + available;
    return reachable == 0 ? 0.0 : 100.0 * static_cast<double>(used()) / static_cast<double>(reachable);
  }

  std::optional<Disk> disk_from_blocks(
      std::uint64_t block_size, std::uint64_t blocks, std::uint64_t free_blocks, std::uint64_t available_blocks
  ) {
    if (block_size == 0 || blocks == 0 || free_blocks > blocks) {
      return std::nullopt;
    }
    // What the user may fill is never more than what is free.
    return Disk{blocks * block_size, free_blocks * block_size, std::min(available_blocks, free_blocks) * block_size};
  }

  std::string format_disk_used_number(const Disk& disk) { return in_unit(disk.used(), unit_for(disk.used())); }

  std::string format_disk_used(const Disk& disk) {
    return format_disk_used_number(disk) + " " + unit_for(disk.used()).name;
  }

  std::string disk_tooltip(const std::optional<Disk>& disk) {
    if (!disk) {
      return "Disk";
    }
    const Unit unit = unit_for(disk->total);
    return std::format(
        "Disk {} of {} {} ({})", in_unit(disk->used(), unit), in_unit(disk->total, unit), unit.name,
        format_percent(disk->percent())
    );
  }

  std::string cpu_tooltip(std::optional<double> percent, std::optional<double> temperature) {
    std::string text = "CPU";
    if (percent) {
      text += " " + format_percent(*percent);
    }
    if (temperature) {
      text += (percent ? ", " : " ") + format_temperature(*temperature);
    }
    return text;
  }

  std::string ram_tooltip(const std::optional<Memory>& memory) {
    if (!memory) {
      return "RAM";
    }
    return std::format(
        "RAM {} of {:.1f} GiB ({})", format_used_number(*memory),
        static_cast<double>(memory->total_kib / 1024) / 1024.0, format_percent(memory->percent())
    );
  }

  double tint(double value, double activity, double critical) {
    if (critical <= 0.0 || value <= 0.0 || value <= activity) {
      return 0.0;
    }
    if (value >= critical) {
      return 1.0;
    }
    return 0.25 + 0.75 * (value - activity) / (critical - activity);
  }

} // namespace shelly::sysmon
