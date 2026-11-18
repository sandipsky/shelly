#pragma once

#include "core/launcher.hpp"
#include "services/app_identity.hpp"

#include <memory>
#include <sigc++/signal.h>
#include <vector>

using GMainContext = struct _GMainContext;
using GAppInfoMonitor = struct _GAppInfoMonitor;

namespace shelly {
  class SerialWorker;
}

namespace shelly::services {

  // One application the launcher offers (LCH-03; docs/parity/launcher.md, "Application
  // entries"): shown in menus (NoDisplay, Hidden, OnlyShowIn and NotShowIn honoured).
  struct LaunchableApp {
    std::string id;                // The desktop id without ".desktop".
    std::string path;              // The desktop file: the key of its launch count.
    std::string name;              // Name=, localised.
    std::string description;       // GenericName=, else Comment= (LCH-03).
    std::string icon;              // Icon=: a themed name or a path; empty for none.
    std::string exec;              // Exec=, raw: escapes not yet decoded.
    std::string working_directory; // Path=
    bool terminal = false;         // Terminal=
    bool dbus_activatable = false; // DBusActivatable=
    launcher::Searchable searchable;

    bool operator==(const LaunchableApp&) const = default;
  };

  // The installed applications, as far as window icons and names need them (AW-04).
  //
  // Reading every desktop file is a file scan, so it runs on a worker thread and the
  // result is handed to the main loop (NFR-01). Until the first scan lands the list is
  // empty and callers fall back to what they have. The list is read again when
  // applications are installed or removed.
  //
  // The same scan gives the launcher's list (LCH-03).
  class AppIndex {
  public:
    AppIndex();
    ~AppIndex();
    AppIndex(const AppIndex&) = delete;
    AppIndex& operator=(const AppIndex&) = delete;

    // Sorted by name. Empty until the first scan has finished.
    [[nodiscard]] const std::vector<AppEntry>& entries() const { return entries_; }

    // What the launcher lists, in its alphabetical order (strcoll on the lower-cased
    // name, as the reference). Empty until the first scan has finished.
    [[nodiscard]] const std::vector<LaunchableApp>& launchable() const { return launchable_; }

    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    void rescan();

    std::vector<AppEntry> entries_;
    std::vector<LaunchableApp> launchable_;
    sigc::signal<void()> signal_changed_;

    GMainContext* context_;
    GAppInfoMonitor* monitor_ = nullptr;
    unsigned long monitor_handler_ = 0;
    std::shared_ptr<bool> alive_;
    std::unique_ptr<SerialWorker> worker_;
  };

} // namespace shelly::services
