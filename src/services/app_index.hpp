#pragma once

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

  // The installed applications, as far as window icons and names need them (AW-04).
  //
  // Reading every desktop file is a file scan, so it runs on a worker thread and the
  // result is handed to the main loop (NFR-01). Until the first scan lands the list is
  // empty and callers fall back to what they have. The list is read again when
  // applications are installed or removed.
  //
  // The launcher's application list (M4) will grow out of this.
  class AppIndex {
  public:
    AppIndex();
    ~AppIndex();
    AppIndex(const AppIndex&) = delete;
    AppIndex& operator=(const AppIndex&) = delete;

    // Sorted by name. Empty until the first scan has finished.
    [[nodiscard]] const std::vector<AppEntry>& entries() const { return entries_; }

    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    void rescan();

    std::vector<AppEntry> entries_;
    sigc::signal<void()> signal_changed_;

    GMainContext* context_;
    GAppInfoMonitor* monitor_ = nullptr;
    unsigned long monitor_handler_ = 0;
    std::shared_ptr<bool> alive_;
    std::unique_ptr<SerialWorker> worker_;
  };

} // namespace shelly::services
