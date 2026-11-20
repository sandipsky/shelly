#pragma once

#include "core/launcher.hpp"
#include "services/app_index.hpp"
#include "services/dbus.hpp"

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

using GMainContext = struct _GMainContext;

namespace shelly {
  class SerialWorker;
}

namespace shelly::services {

  // The launcher's applications (LCH-03 to LCH-07; docs/parity/launcher.md): what a query
  // lists, and starting the one chosen.
  //
  //   - Ranking is the reference's (core/launcher.hpp), with its usage boost. Launch
  //     counts live in `usage_file` (mode 0600), read and written off the main loop.
  //   - A DBusActivatable application that is already running is activated over D-Bus;
  //     anything else starts from its Exec line, detached from the shell in a session of
  //     its own, stdio on /dev/null, with the activation token in its environment so it
  //     can take focus (LCH-07). Terminal applications are wrapped in a terminal.
  class LauncherService {
  public:
    LauncherService(AppIndex& apps, std::filesystem::path usage_file);
    ~LauncherService();
    LauncherService(const LauncherService&) = delete;
    LauncherService& operator=(const LauncherService&) = delete;

    // The applications for `query`, best first, as indexes into AppIndex::launchable().
    // With an empty query they are alphabetical unless `recent_first` (LCH-09), which
    // puts the launched ones first, by launch count.
    [[nodiscard]] std::vector<launcher::Ranked> query(std::string_view query, bool recent_first) const;

    [[nodiscard]] const std::vector<LaunchableApp>& apps() const { return apps_.launchable(); }

    // The installed applications changed: indexes from query() are no longer valid.
    [[nodiscard]] sigc::signal<void()>& signal_apps_changed() { return apps_.signal_changed(); }

    // Starts `app`. `activation_token` may be empty. `done` runs on the main loop: true
    // when it started (its launch is then counted), false when it could not.
    void launch(const LaunchableApp& app, std::string activation_token, std::function<void(bool)> done);

  private:
    void exec(const LaunchableApp& app, const std::string& token, const std::function<void(bool)>& done);
    void record(const std::string& path);

    AppIndex& apps_;
    std::filesystem::path usage_file_;
    std::map<std::string, int> usage_;
    GMainContext* context_;
    std::shared_ptr<bool> alive_;
    std::unique_ptr<SerialWorker> worker_;
    dbus::Lifetime lifetime_;
  };

} // namespace shelly::services
