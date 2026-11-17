// Ported from the reference's src/system/brightness_service.cpp (sysfs and logind parts).
// Copyright (c) 2026 noctalia-dev, MIT licence (THIRD_PARTY_NOTICES.md).

#include "services/brightness_service.hpp"

#include "core/battery.hpp"
#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/serial_worker.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <giomm/file.h>
#include <glib.h>
#include <tuple>

namespace shelly::services {

  namespace fs = std::filesystem;

  namespace {

    constexpr log::Domain kLog{"brightness"};

    std::optional<int> read_int(const fs::path& path) {
      std::ifstream file(path);
      long long value = 0;
      if (!(file >> value)) {
        return std::nullopt;
      }
      return static_cast<int>(std::clamp<long long>(value, 0, 1 << 30));
    }

    std::string read_word(const fs::path& path) {
      std::ifstream file(path);
      std::string word;
      file >> word;
      return word;
    }

    // The reference's ranking (brightness_service.cpp, chooseBacklight): raw before
    // platform before firmware before anything else.
    int type_rank(const std::string& type) {
      if (type == "raw") {
        return 0;
      }
      if (type == "platform") {
        return 1;
      }
      if (type == "firmware") {
        return 2;
      }
      return 3;
    }

    int name_penalty(const std::string& name) {
      if (name.starts_with("nvidia")) {
        return 2;
      }
      if (name.starts_with("acpi_video")) {
        return 1;
      }
      return 0;
    }

    bool is_under(const fs::path& path, const fs::path& base) {
      if (path.empty() || base.empty()) {
        return false;
      }
      auto [end, unused] = std::mismatch(base.begin(), base.end(), path.begin(), path.end());
      (void)unused;
      return end == base.end();
    }

  } // namespace

  std::map<std::string, BrightnessService::Device>
  discover_backlights(const std::string& root, const std::vector<std::string>& connectors) {
    struct Candidate {
      BrightnessService::Device device;
      bool exact = false;
      int type = 3;
      int penalty = 0;
    };
    std::map<std::string, std::vector<Candidate>> found;
    std::error_code error;

    // DRM connectors present now: "card1-eDP-1" for the output "eDP-1".
    std::map<std::string, fs::path> drm;
    for (const fs::directory_entry& entry : fs::directory_iterator(fs::path(root) / "class/drm", error)) {
      const std::string name = entry.path().filename().string();
      const std::size_t dash = name.find('-');
      if (!name.starts_with("card") || dash == std::string::npos) {
        continue;
      }
      const std::string connector = name.substr(dash + 1);
      if (std::ranges::find(connectors, connector) != connectors.end()) {
        drm[connector] = fs::weakly_canonical(entry.path(), error);
      }
    }

    for (const fs::directory_entry& entry : fs::directory_iterator(fs::path(root) / "class/backlight", error)) {
      const fs::path path = entry.path();
      const std::optional<int> maximum = read_int(path / "max_brightness");
      if (!maximum || *maximum <= 0) {
        continue;
      }
      Candidate candidate;
      candidate.device.name = path.filename().string();
      candidate.device.path = path.string();
      candidate.device.maximum = *maximum;
      candidate.device.raw = std::clamp(read_int(path / "brightness").value_or(*maximum), 0, *maximum);
      candidate.type = type_rank(read_word(path / "type"));
      candidate.penalty = name_penalty(candidate.device.name);

      std::error_code canonical_error;
      const fs::path device = fs::weakly_canonical(path / "device", canonical_error);
      std::string output;
      for (const auto& [connector, drm_path] : drm) {
        if (!canonical_error && (device == drm_path || is_under(device, drm_path))) {
          output = connector;
          candidate.exact = true;
          break;
        }
      }
      if (output.empty()) {
        // Otherwise it lights the internal panel, if there is one.
        const auto internal =
            std::ranges::find_if(connectors, [](const std::string& name) { return name.starts_with("eDP"); });
        if (internal == connectors.end()) {
          continue;
        }
        output = *internal;
      }
      found[output].push_back(std::move(candidate));
    }

    std::map<std::string, BrightnessService::Device> chosen;
    for (auto& [connector, candidates] : found) {
      std::ranges::sort(candidates, [](const Candidate& a, const Candidate& b) {
        return std::tuple(!a.exact, a.type, a.penalty, -a.device.maximum, a.device.name)
            < std::tuple(!b.exact, b.type, b.penalty, -b.device.maximum, b.device.name);
      });
      chosen[connector] = candidates.front().device;
    }
    return chosen;
  }

  // The writes of one backlight: one in flight, the newest value waiting behind it.
  struct BrightnessService::Write {
    bool in_flight = false;
    std::optional<int> pending;
  };

  BrightnessService::BrightnessService()
      : session_(
            G_BUS_TYPE_SYSTEM, "org.freedesktop.login1", "/org/freedesktop/login1/session/auto",
            "org.freedesktop.login1.Session"
        ),
        context_(g_main_context_ref_thread_default()), alive_(std::make_shared<bool>(true)),
        worker_(std::make_unique<SerialWorker>()) {}

  BrightnessService::~BrightnessService() {
    for (auto& [connector, monitor] : monitors_) {
      monitor->cancel();
    }
    alive_.reset();
    worker_.reset();
    g_main_context_unref(context_);
  }

  void BrightnessService::set_outputs(std::vector<std::string> connectors) {
    std::ranges::sort(connectors);
    if (connectors == outputs_) {
      return;
    }
    outputs_ = std::move(connectors);
    discover();
  }

  bool BrightnessService::available(const std::string& connector) const { return devices_.contains(connector); }

  std::optional<double> BrightnessService::level(const std::string& connector) const {
    const auto found = devices_.find(connector);
    if (found == devices_.end()) {
      return std::nullopt;
    }
    return static_cast<double>(found->second.raw) / found->second.maximum;
  }

  void BrightnessService::discover() {
    const unsigned int generation = ++generation_;
    std::weak_ptr<bool> alive = alive_;
    GMainContext* context = context_;
    std::vector<std::string> outputs = outputs_;
    worker_->post([this, generation, alive, context, outputs] {
      std::map<std::string, Device> found = discover_backlights("/sys", outputs);
      post_to_main_context(context, [this, generation, alive, found = std::move(found)] {
        if (alive.expired() || generation != generation_) {
          return;
        }
        for (auto& [connector, monitor] : monitors_) {
          monitor->cancel();
        }
        monitors_.clear();
        devices_ = found;
        for (const auto& [connector, device] : devices_) {
          kLog.debug("{} is lit by the backlight {}", connector, device.name);
          watch(connector, device);
        }
        signal_changed_.emit();
      });
    });
  }

  // Another program changed the level (brightnessctl, a key bound in the compositor).
  void BrightnessService::watch(const std::string& connector, const Device& device) {
    try {
      const Glib::RefPtr<Gio::FileMonitor> monitor =
          Gio::File::create_for_path(device.path + "/brightness")->monitor_file();
      monitor->signal_changed().connect(
          [this, connector](const Glib::RefPtr<Gio::File>&, const Glib::RefPtr<Gio::File>&, Gio::FileMonitor::Event) {
            reread(connector);
          }
      );
      monitors_[connector] = monitor;
    } catch (const Glib::Error& error) {
      kLog.warning_once("monitor", "cannot watch the backlight for changes: " + std::string{error.what()});
    }
  }

  void BrightnessService::reread(const std::string& connector) {
    const auto found = devices_.find(connector);
    if (found == devices_.end()) {
      return;
    }
    const std::string path = found->second.path;
    const unsigned int generation = generation_;
    std::weak_ptr<bool> alive = alive_;
    GMainContext* context = context_;
    worker_->post([this, path, connector, generation, alive, context] {
      const std::optional<int> raw = read_int(fs::path(path) / "brightness");
      post_to_main_context(context, [this, connector, generation, alive, raw] {
        if (alive.expired() || generation != generation_ || !raw) {
          return;
        }
        const auto device = devices_.find(connector);
        const auto pending = writes_.find(connector);
        // While Shelly's own writes are on their way, the file lags behind them.
        if (device == devices_.end() || (pending != writes_.end() && pending->second->in_flight)) {
          return;
        }
        const int value = std::clamp(*raw, 0, device->second.maximum);
        if (value != device->second.raw) {
          device->second.raw = value;
          signal_changed_.emit();
        }
      });
    });
  }

  void BrightnessService::set_level(const std::string& connector, double level) {
    const auto found = devices_.find(connector);
    if (found == devices_.end()) {
      return;
    }
    const int maximum = found->second.maximum;
    const double clamped = std::clamp(level, battery::kMinimumBrightness, 1.0);
    write(connector, static_cast<int>(std::lround(clamped * maximum)));
  }

  void BrightnessService::step(const std::string& connector, int steps) {
    const auto found = devices_.find(connector);
    if (found == devices_.end() || steps == 0) {
      return;
    }
    write(
        connector,
        battery::brightness_step(found->second.raw, found->second.maximum, steps, battery::kMinimumBrightness)
    );
  }

  void BrightnessService::write(const std::string& connector, int raw) {
    Device& device = devices_.at(connector);
    if (raw == device.raw) {
      return;
    }
    device.raw = raw; // Shown at once, as the reference does.
    signal_changed_.emit();

    std::unique_ptr<Write>& state = writes_[connector];
    if (!state) {
      state = std::make_unique<Write>();
    }
    if (state->in_flight) {
      state->pending = raw;
      return;
    }
    state->pending = raw;
    send(connector);
  }

  void BrightnessService::send(const std::string& connector) {
    const auto device = devices_.find(connector);
    Write& state = *writes_.at(connector);
    if (device == devices_.end() || !state.pending) {
      state.in_flight = false;
      return;
    }
    const int raw = *state.pending;
    state.pending.reset();
    state.in_flight = true;
    const std::string name = device->second.name;
    const std::string path = device->second.path;

    const auto done = [this, connector] {
      const auto found = writes_.find(connector);
      if (found == writes_.end()) {
        return;
      }
      found->second->in_flight = false;
      if (found->second->pending) {
        send(connector);
      }
    };

    session_.call(
        "SetBrightness", g_variant_new("(ssu)", "backlight", name.c_str(), static_cast<guint32>(raw)),
        [this, raw, path, done](dbus::Reply reply) {
          if (reply.ok()) {
            done();
            return;
          }
          // Without logind (or without an active session) write sysfs directly; that
          // needs write access, usually a udev rule or the video group.
          kLog.warning_once("logind", "logind cannot set the brightness (" + reply.error + "); writing sysfs instead");
          std::weak_ptr<bool> alive = alive_;
          GMainContext* context = context_;
          worker_->post([raw, path, alive, context, done] {
            std::ofstream file(fs::path(path) / "brightness");
            file << raw;
            file.flush();
            if (!file) {
              kLog.warning_once("sysfs", "cannot write the brightness to " + path);
            }
            post_to_main_context(context, [alive, done] {
              if (!alive.expired()) {
                done();
              }
            });
          });
        }
    );
  }

} // namespace shelly::services
