#pragma once

#include "services/dbus.hpp"

#include <giomm/filemonitor.h>
#include <map>
#include <memory>
#include <optional>
#include <sigc++/signal.h>
#include <string>
#include <vector>

using GMainContext = struct _GMainContext;

namespace shelly {
  class SerialWorker;
}

namespace shelly::services {

  // Screen brightness per output, from the sysfs backlight (BAT-02, BAT-03 row 2, BAT-04;
  // docs/parity/battery.md). Ported from the reference's src/system/brightness_service.cpp
  // without DDC/CI (D128).
  //
  //   - Each backlight is matched to the output it lights: exactly through DRM, or else
  //     the internal panel (eDP). The reference's ranking picks one per output.
  //   - Writes go through logind's Session.SetBrightness, which needs no permissions,
  //     and fall back to writing sysfs. At most one write per backlight is in flight;
  //     the newest value waits behind it.
  //   - Changes made by other programs are noticed by watching the brightness file.
  //   - Scanning, reading and the fallback write run on a worker (NFR-01).
  class BrightnessService {
  public:
    BrightnessService();
    ~BrightnessService();
    BrightnessService(const BrightnessService&) = delete;
    BrightnessService& operator=(const BrightnessService&) = delete;

    // The outputs present, by connector name. Discovery runs again for every change.
    void set_outputs(std::vector<std::string> connectors);

    // Whether this output's brightness can be changed.
    [[nodiscard]] bool available(const std::string& connector) const;
    // 0 to 1; nothing without a backlight.
    [[nodiscard]] std::optional<double> level(const std::string& connector) const;

    // Sets the level, kept between the reference's minimum and 1.
    void set_level(const std::string& connector, double level);
    // BAT-02: `steps` scroll steps, positive is brighter.
    void step(const std::string& connector, int steps);

    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

    // One backlight as discovery found it. Public for the worker's results.
    struct Device {
      std::string name; // sysfs name, what logind's SetBrightness takes.
      std::string path; // /sys/class/backlight/<name>
      int maximum = 0;
      int raw = 0;
    };

  private:
    struct Write;

    void discover();
    void watch(const std::string& connector, const Device& device);
    void reread(const std::string& connector);
    void write(const std::string& connector, int raw);
    void send(const std::string& connector);

    std::vector<std::string> outputs_;
    std::map<std::string, Device> devices_; // By connector.
    std::map<std::string, Glib::RefPtr<Gio::FileMonitor>> monitors_;
    std::map<std::string, std::unique_ptr<Write>> writes_;
    unsigned int generation_ = 0;

    dbus::Proxy session_; // logind's session of this process.
    sigc::signal<void()> signal_changed_;
    GMainContext* context_;
    std::shared_ptr<bool> alive_;
    std::unique_ptr<SerialWorker> worker_;
  };

  // Discovery itself, without the service: which backlight lights which output. Reads
  // sysfs below `root` (normally "/sys"), so it can be tested against a fake tree.
  [[nodiscard]] std::map<std::string, BrightnessService::Device>
  discover_backlights(const std::string& root, const std::vector<std::string>& connectors);

} // namespace shelly::services
