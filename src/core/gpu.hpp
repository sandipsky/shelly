#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The rules of the GPU widget (GPU-01 to GPU-13): pure, unit-tested from text. The
// system monitor reads the files and talks to NVML; this decides which card is which,
// turns counters into figures and says when a card may be read at all.
namespace shelly::gpu {

  inline constexpr std::uint32_t kIntel = 0x8086;
  inline constexpr std::uint32_t kAmd = 0x1002;
  inline constexpr std::uint32_t kNvidia = 0x10de;

  // A graphics card as sysfs describes it (/sys/class/drm/card<N>/device).
  struct Card {
    std::string address;      // Its PCI address, "0000:01:00.0".
    std::uint32_t vendor = 0; // PCI vendor id.
    std::string driver;       // "i915", "xe", "amdgpu", "nvidia", "nouveau"; empty without one.
    bool boot_vga = false;    // The adapter the firmware started the screen on.

    bool operator==(const Card&) const = default;
  };

  // A card from the text of its device/uevent (DRIVER=, PCI_CLASS=, PCI_ID=,
  // PCI_SLOT_NAME=). Nothing unless it is a PCI display controller (class 03xxxx): a
  // virtual or platform device is no card the widget can read (GPU-10).
  [[nodiscard]] std::optional<Card> parse_uevent(std::string_view uevent);

  enum class Kind { Integrated, Discrete };

  [[nodiscard]] std::string_view kind_id(Kind kind);                      // "integrated", as config.toml spells it
  [[nodiscard]] std::optional<Kind> kind_from_id(std::string_view value); // The other way round.

  // Which card is integrated and which discrete (GPU-10), one answer per card:
  //   - NVIDIA is discrete; Intel at 00:02.0 is integrated, anywhere else discrete (Arc).
  //   - Any other card is told by its company: discrete beside a known integrated card,
  //     integrated beside a known discrete one.
  //   - Among cards nothing is known about, the firmware's adapter (boot_vga) is the
  //     integrated one, or the last by address when none or all are marked.
  //   - A single card nothing is known about counts as discrete.
  [[nodiscard]] std::vector<Kind> classify(const std::vector<Card>& cards);

  struct Choice {
    std::optional<std::size_t> card; // Index of the card to read; nothing without any.
    bool has_integrated = false;
    bool has_discrete = false;

    [[nodiscard]] bool has_both() const { return has_integrated && has_discrete; }
    bool operator==(const Choice&) const = default;
  };

  // GPU-03: the first card of the wanted kind, or, where the machine has none of that
  // kind, the first of the other.
  [[nodiscard]] Choice choose(const std::vector<Kind>& kinds, Kind wanted);

  // ---- Usage from the clients' engine time (GPU-11) -------------------------------------------

  // Intel's drivers keep no figure for the card as a whole. They tell each program that
  // has the card open how long it has kept each kind of engine busy, in
  // /proc/<pid>/fdinfo/<fd> (the kernel's drm-usage-stats); the card's usage is the sum.

  // How long one client has kept one kind of engine busy.
  struct EngineTime {
    std::uint64_t busy = 0;    // i915: nanoseconds. xe: ticks of the engine's own clock.
    std::uint64_t total = 0;   // xe: that clock itself. 0 where busy is in nanoseconds.
    unsigned int capacity = 1; // How many engines of this kind the card has.

    bool operator==(const EngineTime&) const = default;
  };

  // One program's hold on a card, as its fdinfo describes it.
  struct Client {
    std::uint64_t id = 0;                      // drm-client-id: the same for every copy of the descriptor.
    std::map<std::string, EngineTime> engines; // By kind: "render", "video"; "rcs", "vcs" under xe.

    bool operator==(const Client&) const = default;
  };

  // Nothing for a descriptor the kernel does not describe as a DRM client (before 5.19).
  [[nodiscard]] std::optional<Client> parse_fdinfo(std::string_view fdinfo);

  // Every client of one card, at one moment.
  struct EngineSample {
    std::map<std::uint64_t, std::map<std::string, EngineTime>> clients; // By client id.
    std::int64_t at_ms = 0;                                             // On a monotonic clock.
    // False when the card has clients and none is told its engine time: an old kernel,
    // or hardware the driver keeps no such count for. A card without clients is told: idle.
    bool told = true;
  };

  // How busy the card was between two samples, 0 to 100: for each kind of engine the
  // time all clients kept it busy, as a share of the time that passed and of the engines
  // of that kind; the card is as busy as its busiest kind. A client that was not in the
  // earlier sample starts counting from this one. Nothing when no time passed, or when
  // either sample was not told.
  [[nodiscard]] std::optional<double> engine_percent(const EngineSample& previous, const EngineSample& current);

  // ---- Leaving a sleeping card asleep (GPU-12) ------------------------------------------------

  // power/runtime_status of the card's device: true while it is powered down or on its
  // way there or back. Anything else, a missing file included, counts as awake.
  [[nodiscard]] bool asleep(std::string_view runtime_status);

  // Whether the kernel may power the card down when nothing uses it: power/control says
  // "auto". With "on", or without the file, it never does.
  [[nodiscard]] bool may_sleep(std::string_view power_control);

  // The NVIDIA driver's own word on it, from /proc/driver/nvidia/gpus/<address>/power:
  // false when its "Runtime D3 status" is not "Enabled", so the card never powers down
  // whatever power/control says. True when the text has no such line.
  [[nodiscard]] bool nvidia_may_sleep(std::string_view power);

  // A card that may sleep and reports no load is read this seldom, so that reading it
  // does not keep it awake: longer than any driver waits before powering a card down.
  inline constexpr std::int64_t kIdleReadMs = 30'000;

  struct Pace {
    bool may_sleep = false;                   // may_sleep(), and nvidia_may_sleep() for NVIDIA.
    bool asleep = false;                      // asleep(), now.
    bool was_asleep = false;                  // asleep() at the tick before.
    bool awaiting_usage = false;              // A first engine sample was taken; the next gives the usage.
    std::optional<double> usage;              // The last usage read, if any.
    std::optional<std::int64_t> last_read_ms; // When the card was last read.
    std::int64_t now_ms = 0;
  };

  // Whether to read the card at this tick:
  //   - never while it sleeps: reading would wake it;
  //   - always when it cannot sleep, was never read, has just woken, or owes a usage;
  //   - every tick while it shows load, and every kIdleReadMs while it shows none.
  [[nodiscard]] bool due(const Pace& pace);

  // ---- Text -----------------------------------------------------------------------------------

  // GPU-06: "GPU 12 %, 49 °C"; with both kinds in the machine "Discrete GPU 12 %, 49 °C".
  // A figure the card does not report is left out; asleep reads "Discrete GPU asleep";
  // before the first value just the name.
  [[nodiscard]] std::string
  tooltip(std::optional<Kind> named, bool is_asleep, std::optional<double> usage, std::optional<double> temperature);

  // The reference's thresholds for the tint (src/system/sysmon_threshold_profile.h, as
  // docs/parity/system-monitor.md lists them).
  inline constexpr double kUsageActivity = 50.0;
  inline constexpr double kUsageCritical = 95.0;
  inline constexpr double kTemperatureActivity = 60.0;
  inline constexpr double kTemperatureCritical = 85.0;

} // namespace shelly::gpu
