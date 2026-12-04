#pragma once

#include "core/gpu.hpp"
#include "core/sysmon.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// Where this machine keeps the figures of the CPU and GPU widgets (SYS-05, GPU-10,
// GPU-11): the graphics cards under /sys/class/drm and the temperature sensors under
// /sys/class/hwmon and /sys/class/thermal. The system monitor asks on its worker thread,
// Settings on one of its own (NFR-01); nothing here touches a card's hardware, so a
// sleeping card stays asleep (GPU-12).
namespace shelly::services::sysmon_probe {

  // One graphics card and the files its figures come from.
  struct GpuSource {
    gpu::Card card;
    gpu::Kind kind = gpu::Kind::Discrete;
    std::string device;             // /sys/class/drm/card<N>/device
    bool clients = false;           // Intel: usage is summed from the engine time of its clients (GPU-11).
    std::vector<std::string> nodes; // Its device files, "/dev/dri/card1" and "/dev/dri/renderD128".
    std::string busy_percent;       // AMD: gpu_busy_percent.
    std::string temperature;        // The card's own hwmon temp1_input; empty without one.
    bool nvml = false;              // NVIDIA's driver: both figures come from its library.

    [[nodiscard]] bool has_usage() const { return nvml || clients || !busy_percent.empty(); }
  };

  struct Probe {
    std::vector<GpuSource> gpus;           // By PCI address.
    std::optional<std::string> cpu_sensor; // The file with the CPU's temperature (SYS-05).

    // Where a card's temperature is read: its own sensor, or for an integrated card
    // without one the CPU's, whose die it shares (GPU-11). Empty when there is neither;
    // NVML's cards have none here.
    [[nodiscard]] std::string temperature_file(const GpuSource& source) const;
    [[nodiscard]] bool has_temperature(const GpuSource& source) const {
      return source.nvml || !temperature_file(source).empty();
    }
  };

  // Looks under `root`, which is "/" except in tests.
  [[nodiscard]] Probe probe(const std::filesystem::path& root = "/");

  // How full the filesystem at `mount` is (DISK-10): one question to the kernel, which
  // reads nothing from the disk for it. Nothing when it cannot be asked.
  [[nodiscard]] std::optional<sysmon::Disk> read_disk(const std::filesystem::path& mount = "/");

  // The whole of a small file, or nothing when it cannot be read.
  [[nodiscard]] std::optional<std::string> read_text(const std::filesystem::path& path);

} // namespace shelly::services::sysmon_probe
