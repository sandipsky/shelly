#include "services/sysmon_probe.hpp"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <fstream>
#include <sstream>
#include <string_view>
#include <sys/statvfs.h>
#include <system_error>

namespace shelly::services::sysmon_probe {

  namespace {

    namespace fs = std::filesystem;

    std::string trimmed(std::string text) {
      const std::size_t last = text.find_last_not_of(" \t\r\n");
      text.resize(last == std::string::npos ? 0 : last + 1);
      return text;
    }

    bool present(const fs::path& path) {
      std::error_code error;
      return fs::exists(path, error);
    }

    // "hwmon12" with prefix "hwmon" is 12; nothing for any other name.
    std::optional<int> numbered(std::string_view name, std::string_view prefix, std::string_view suffix = {}) {
      if (!name.starts_with(prefix) || !name.ends_with(suffix) || name.size() <= prefix.size() + suffix.size()) {
        return std::nullopt;
      }
      const std::string_view digits = name.substr(prefix.size(), name.size() - prefix.size() - suffix.size());
      int value = 0;
      const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
      if (error != std::errc{} || end != digits.data() + digits.size()) {
        return std::nullopt;
      }
      return value;
    }

    // The entries of `directory` named <prefix><number><suffix>, by number.
    std::vector<fs::path>
    numbered_entries(const fs::path& directory, std::string_view prefix, std::string_view suffix) {
      std::vector<std::pair<int, fs::path>> found;
      std::error_code error;
      for (fs::directory_iterator entry(directory, error), end; !error && entry != end; entry.increment(error)) {
        if (const std::optional<int> number = numbered(entry->path().filename().string(), prefix, suffix)) {
          found.emplace_back(*number, entry->path());
        }
      }
      std::ranges::sort(found, {}, &std::pair<int, fs::path>::first);
      std::vector<fs::path> paths;
      for (auto& [number, path] : found) {
        paths.push_back(std::move(path));
      }
      return paths;
    }

    // Every temperature input of the hwmon chips, then the thermal zones.
    std::vector<sysmon::Sensor> sensors(const fs::path& root) {
      std::vector<sysmon::Sensor> out;
      for (const fs::path& chip : numbered_entries(root / "sys/class/hwmon", "hwmon", "")) {
        const std::optional<std::string> name = read_text(chip / "name");
        if (!name) {
          continue;
        }
        for (const fs::path& input : numbered_entries(chip, "temp", "_input")) {
          std::string label_file = input.filename().string();
          label_file.replace(label_file.size() - std::string_view{"_input"}.size(), std::string::npos, "_label");
          out.push_back(
              {trimmed(*name), trimmed(read_text(chip / label_file).value_or(std::string{})), input.string()}
          );
        }
      }
      for (const fs::path& zone : numbered_entries(root / "sys/class/thermal", "thermal_zone", "")) {
        if (const std::optional<std::string> type = read_text(zone / "type"); type && present(zone / "temp")) {
          out.push_back({trimmed(*type), {}, (zone / "temp").string()});
        }
      }
      return out;
    }

    // GPU-11: the files a card's driver keeps its figures in.
    void find_sources(GpuSource& source, const fs::path& device) {
      const std::string& driver = source.card.driver;
      if (driver == "nvidia") {
        source.nvml = true;
        return;
      }
      if (driver == "i915" || driver == "xe") {
        source.clients = true;
        // The card's clients are found by the device file they hold open.
        for (const std::string_view prefix : {"card", "renderD"}) {
          for (const fs::path& node : numbered_entries(device / "drm", prefix, "")) {
            source.nodes.push_back("/dev/dri/" + node.filename().string());
          }
        }
      } else if (driver == "amdgpu" && present(device / "gpu_busy_percent")) {
        source.busy_percent = (device / "gpu_busy_percent").string();
      }
      for (const fs::path& chip : numbered_entries(device / "hwmon", "hwmon", "")) {
        if (present(chip / "temp1_input")) {
          source.temperature = (chip / "temp1_input").string();
          break;
        }
      }
    }

  } // namespace

  std::optional<std::string> read_text(const fs::path& path) {
    std::ifstream file(path);
    if (!file) {
      return std::nullopt;
    }
    std::ostringstream text;
    text << file.rdbuf();
    if (file.bad()) {
      return std::nullopt;
    }
    return text.str();
  }

  std::optional<sysmon::Disk> read_disk(const fs::path& mount) {
    struct statvfs answer{};
    int result = 0;
    do {
      result = ::statvfs(mount.c_str(), &answer);
    } while (result != 0 && errno == EINTR);
    if (result != 0) {
      return std::nullopt;
    }
    return sysmon::disk_from_blocks(answer.f_frsize, answer.f_blocks, answer.f_bfree, answer.f_bavail);
  }

  std::string Probe::temperature_file(const GpuSource& source) const {
    if (!source.temperature.empty()) {
      return source.temperature;
    }
    if (source.kind == gpu::Kind::Integrated && !source.nvml && cpu_sensor) {
      return *cpu_sensor;
    }
    return {};
  }

  Probe probe(const fs::path& root) {
    Probe result;

    const std::vector<sysmon::Sensor> found = sensors(root);
    if (const std::optional<std::size_t> cpu = sysmon::choose_cpu_sensor(found)) {
      result.cpu_sensor = found[*cpu].path;
    }

    // card0, card1: the cards themselves. card0-eDP-1 and the like are their connectors.
    std::vector<std::pair<gpu::Card, fs::path>> cards;
    for (const fs::path& card : numbered_entries(root / "sys/class/drm", "card", "")) {
      const std::optional<std::string> uevent = read_text(card / "device/uevent");
      if (!uevent) {
        continue;
      }
      std::optional<gpu::Card> parsed = gpu::parse_uevent(*uevent);
      if (!parsed) {
        continue;
      }
      parsed->boot_vga = trimmed(read_text(card / "device/boot_vga").value_or(std::string{})) == "1";
      cards.emplace_back(std::move(*parsed), card);
    }
    std::ranges::sort(cards, {}, [](const auto& entry) -> const std::string& { return entry.first.address; });

    std::vector<gpu::Card> plain;
    for (const auto& [card, path] : cards) {
      plain.push_back(card);
    }
    const std::vector<gpu::Kind> kinds = gpu::classify(plain);
    for (std::size_t i = 0; i < cards.size(); ++i) {
      GpuSource source;
      source.card = cards[i].first;
      source.kind = kinds[i];
      source.device = (cards[i].second / "device").string();
      find_sources(source, cards[i].second / "device");
      result.gpus.push_back(std::move(source));
    }
    return result;
  }

} // namespace shelly::services::sysmon_probe
