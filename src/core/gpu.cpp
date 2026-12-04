#include "core/gpu.hpp"

#include "core/sysmon.hpp"

#include <algorithm>
#include <charconv>

namespace shelly::gpu {

  namespace {

    std::string_view trim(std::string_view text) {
      const std::size_t first = text.find_first_not_of(" \t\r\n");
      if (first == std::string_view::npos) {
        return {};
      }
      return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
    }

    // Calls `line` for each line of `text`.
    template <typename Function> void for_each_line(std::string_view text, Function line) {
      while (!text.empty()) {
        const std::size_t end = text.find('\n');
        line(trim(text.substr(0, end)));
        if (end == std::string_view::npos) {
          return;
        }
        text.remove_prefix(end + 1);
      }
    }

    std::optional<std::uint64_t> decimal(std::string_view text) {
      std::uint64_t value = 0;
      const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
      if (error != std::errc{} || end != text.data() + text.size() || text.empty()) {
        return std::nullopt;
      }
      return value;
    }

    std::optional<std::uint32_t> hex(std::string_view text) {
      std::uint32_t value = 0;
      const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, 16);
      if (error != std::errc{} || end != text.data() + text.size() || text.empty()) {
        return std::nullopt;
      }
      return value;
    }

    // What the vendor and the address alone say about a card.
    std::optional<Kind> known_kind(const Card& card) {
      if (card.vendor == kNvidia) {
        return Kind::Discrete;
      }
      if (card.vendor == kIntel) {
        // Intel's integrated graphics always sit at device 2 of the root bus.
        return card.address.ends_with(":00:02.0") ? Kind::Integrated : Kind::Discrete;
      }
      return std::nullopt;
    }

  } // namespace

  std::optional<Card> parse_uevent(std::string_view uevent) {
    Card card;
    std::optional<std::uint32_t> device_class;
    std::optional<std::uint32_t> vendor;
    for_each_line(uevent, [&](std::string_view line) {
      const std::size_t equals = line.find('=');
      if (equals == std::string_view::npos) {
        return;
      }
      const std::string_view key = line.substr(0, equals);
      const std::string_view value = line.substr(equals + 1);
      if (key == "DRIVER") {
        card.driver = std::string{value};
      } else if (key == "PCI_CLASS") {
        device_class = hex(value);
      } else if (key == "PCI_ID") {
        vendor = hex(value.substr(0, value.find(':')));
      } else if (key == "PCI_SLOT_NAME") {
        card.address = std::string{value};
      }
    });
    // Class 03: display controllers (VGA, 3D, other).
    if (!device_class || (*device_class >> 16) != 0x03 || !vendor || card.address.empty()) {
      return std::nullopt;
    }
    card.vendor = *vendor;
    return card;
  }

  std::string_view kind_id(Kind kind) { return kind == Kind::Integrated ? "integrated" : "discrete"; }

  std::optional<Kind> kind_from_id(std::string_view value) {
    if (value == "integrated") {
      return Kind::Integrated;
    }
    if (value == "discrete") {
      return Kind::Discrete;
    }
    return std::nullopt;
  }

  std::vector<Kind> classify(const std::vector<Card>& cards) {
    std::vector<std::optional<Kind>> known;
    known.reserve(cards.size());
    for (const Card& card : cards) {
      known.push_back(known_kind(card));
    }
    const auto count = [&known](std::optional<Kind> kind) { return std::ranges::count(known, kind); };
    const auto unknown = static_cast<std::size_t>(count(std::nullopt));

    std::vector<Kind> kinds(cards.size(), Kind::Discrete);
    // Among cards nothing is known about, the firmware's adapter is the integrated one.
    std::size_t marked = 0;
    std::size_t last_unknown = 0;
    for (std::size_t i = 0; i < cards.size(); ++i) {
      if (!known[i]) {
        marked += cards[i].boot_vga ? 1 : 0;
        last_unknown = i;
      }
    }
    for (std::size_t i = 0; i < cards.size(); ++i) {
      if (known[i]) {
        kinds[i] = *known[i];
      } else if (count(Kind::Integrated) > 0) {
        kinds[i] = Kind::Discrete;
      } else if (count(Kind::Discrete) > 0) {
        kinds[i] = Kind::Integrated;
      } else if (unknown == 1) {
        kinds[i] = Kind::Discrete;
      } else if (marked > 0 && marked < unknown) {
        kinds[i] = cards[i].boot_vga ? Kind::Integrated : Kind::Discrete;
      } else {
        kinds[i] = i == last_unknown ? Kind::Integrated : Kind::Discrete;
      }
    }
    return kinds;
  }

  Choice choose(const std::vector<Kind>& kinds, Kind wanted) {
    Choice choice;
    std::optional<std::size_t> other;
    for (std::size_t i = 0; i < kinds.size(); ++i) {
      (kinds[i] == Kind::Integrated ? choice.has_integrated : choice.has_discrete) = true;
      if (kinds[i] == wanted) {
        if (!choice.card) {
          choice.card = i;
        }
      } else if (!other) {
        other = i;
      }
    }
    if (!choice.card) {
      choice.card = other;
    }
    return choice;
  }

  std::optional<Client> parse_fdinfo(std::string_view fdinfo) {
    Client client;
    bool has_id = false;
    for_each_line(fdinfo, [&](std::string_view line) {
      const std::size_t colon = line.find(':');
      if (colon == std::string_view::npos) {
        return;
      }
      const std::string_view key = line.substr(0, colon);
      std::string_view value = trim(line.substr(colon + 1));
      constexpr std::string_view kEngine = "drm-engine-";
      constexpr std::string_view kCapacity = "drm-engine-capacity-";
      constexpr std::string_view kCycles = "drm-cycles-";
      constexpr std::string_view kTotalCycles = "drm-total-cycles-";
      if (key == "drm-client-id") {
        if (const std::optional<std::uint64_t> id = decimal(value)) {
          client.id = *id;
          has_id = true;
        }
      } else if (key.starts_with(kCapacity)) {
        if (const std::optional<std::uint64_t> engines = decimal(value); engines && *engines > 0) {
          client.engines[std::string{key.substr(kCapacity.size())}].capacity = static_cast<unsigned int>(*engines);
        }
      } else if (key.starts_with(kEngine)) {
        // "25662044495 ns"
        if (const std::optional<std::uint64_t> busy = decimal(value.substr(0, value.find(' ')))) {
          client.engines[std::string{key.substr(kEngine.size())}].busy = *busy;
        }
      } else if (key.starts_with(kCycles)) {
        if (const std::optional<std::uint64_t> busy = decimal(value)) {
          client.engines[std::string{key.substr(kCycles.size())}].busy = *busy;
        }
      } else if (key.starts_with(kTotalCycles)) {
        if (const std::optional<std::uint64_t> total = decimal(value)) {
          client.engines[std::string{key.substr(kTotalCycles.size())}].total = *total;
        }
      }
    });
    if (!has_id) {
      return std::nullopt;
    }
    return client;
  }

  std::optional<double> engine_percent(const EngineSample& previous, const EngineSample& current) {
    if (current.at_ms <= previous.at_ms || !previous.told || !current.told) {
      return std::nullopt;
    }
    struct Sum {
      double busy = 0.0;
      double clock = 0.0; // How far the engine's own clock moved; 0 for time in nanoseconds.
      bool ticks = false;
      unsigned int capacity = 1;
    };
    std::map<std::string_view, Sum> kinds;
    for (const auto& [id, engines] : current.clients) {
      const auto before = previous.clients.find(id);
      if (before == previous.clients.end()) {
        continue; // New: this sample is its baseline.
      }
      for (const auto& [kind, now] : engines) {
        const auto then = before->second.find(kind);
        if (then == before->second.end() || now.busy < then->second.busy) {
          continue;
        }
        Sum& sum = kinds[kind];
        sum.capacity = std::max(sum.capacity, now.capacity);
        sum.busy += static_cast<double>(now.busy - then->second.busy);
        if (now.total != 0) {
          sum.ticks = true;
          if (now.total > then->second.total) {
            sum.clock = std::max(sum.clock, static_cast<double>(now.total - then->second.total));
          }
        }
      }
    }
    const double elapsed_ns = static_cast<double>(current.at_ms - previous.at_ms) * 1e6;
    double busiest = 0.0;
    for (const auto& [kind, sum] : kinds) {
      const double window = (sum.ticks ? sum.clock : elapsed_ns) * sum.capacity;
      if (window > 0.0) {
        busiest = std::max(busiest, 100.0 * sum.busy / window);
      }
    }
    return std::clamp(busiest, 0.0, 100.0);
  }

  bool asleep(std::string_view runtime_status) {
    const std::string_view status = trim(runtime_status);
    return status == "suspended" || status == "suspending" || status == "resuming";
  }

  bool may_sleep(std::string_view power_control) { return trim(power_control) == "auto"; }

  bool nvidia_may_sleep(std::string_view power) {
    bool found = false;
    bool enabled = false;
    for_each_line(power, [&](std::string_view line) {
      constexpr std::string_view kKey = "Runtime D3 status:";
      if (!found && line.starts_with(kKey)) {
        found = true;
        enabled = line.substr(kKey.size()).find("Enabled") != std::string_view::npos;
      }
    });
    return !found || enabled;
  }

  bool due(const Pace& pace) {
    if (pace.asleep) {
      return false;
    }
    if (!pace.may_sleep || !pace.last_read_ms || pace.was_asleep || pace.awaiting_usage) {
      return true;
    }
    // "0 %" on the bar is no load; anything that shows as 1 % or more is.
    if (pace.usage && *pace.usage >= 0.5) {
      return true;
    }
    return pace.now_ms - *pace.last_read_ms >= kIdleReadMs;
  }

  std::string
  tooltip(std::optional<Kind> named, bool is_asleep, std::optional<double> usage, std::optional<double> temperature) {
    std::string text = !named ? "GPU" : (*named == Kind::Integrated ? "Integrated GPU" : "Discrete GPU");
    if (is_asleep) {
      return text + " asleep";
    }
    if (usage) {
      text += " " + sysmon::format_percent(*usage);
    }
    if (temperature) {
      text += (usage ? ", " : " ") + sysmon::format_temperature(*temperature);
    }
    return text;
  }

} // namespace shelly::gpu
