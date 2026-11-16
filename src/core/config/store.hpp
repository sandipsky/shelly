#pragma once

#include "core/config/snapshot.hpp"
#include "core/config/writer.hpp"

#include <filesystem>
#include <giomm/file.h>
#include <giomm/filemonitor.h>
#include <glibmm/refptr.h>
#include <map>
#include <memory>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <sigc++/slot.h>
#include <string>
#include <string_view>
#include <vector>

using GMainContext = struct _GMainContext;

namespace shelly {
  class SerialWorker;
}

namespace shelly::config {

  // The live configuration of one process (CFG-03 to CFG-06).
  //
  //   read:   file -> parse -> validate against the schema -> snapshot -> per-key signals
  //   write:  set(key, value) -> lock -> re-read -> apply -> temporary file -> rename
  //   watch:  directory monitor -> debounce -> read
  //
  // The shell and the Settings app each own one. They never talk to each other; the
  // file is the only channel between them.
  //
  // All members are for the thread that created the Store, which must be the one that
  // runs the GLib main loop. File reads after start-up and all writes run on a worker
  // thread, so the main loop never waits for the disk or for the lock (NFR-01).
  class Store {
  public:
    // Reloads are held back this long after a file event, so an editor's burst of
    // events, or a slider being dragged in the other process, causes one reload (CFG-05).
    static constexpr unsigned int kDebounceMs = 100;

    explicit Store(std::filesystem::path file);
    ~Store();
    Store(const Store&) = delete;
    Store& operator=(const Store&) = delete;

    // Reads the file now, on the calling thread. For start-up, before the main loop runs.
    void load();

    // Starts watching the file. Changes arrive through the signals below once the main
    // loop runs. Creates the config directory if it does not exist, so it can be watched.
    void watch();

    [[nodiscard]] const std::filesystem::path& file() const { return file_; }

    // The configuration in effect: the file's valid values, and defaults for the rest.
    // While the file has a syntax error this stays at the last good configuration (CFG-03).
    [[nodiscard]] const Snapshot& snapshot() const { return snapshot_; }

    // What is wrong with the file as last read. Empty when it is clean or missing.
    [[nodiscard]] const std::vector<Problem>& problems() const { return problems_; }

    // True while the file cannot be parsed and the last good configuration is in effect.
    [[nodiscard]] bool file_is_broken() const { return broken_; }

    // Changes one setting: takes effect in this process at once, and is written to the
    // file in the background. Returns false, changing nothing, when the key is unknown
    // or the value cannot be used. An out-of-range number is clamped, not refused.
    bool set(std::string_view key, Value value);

    // Removes the key from the file, which puts the setting back to its default (SET-12).
    bool reset(std::string_view key);

    // Several changes written as one file replacement, for edits that only make sense
    // together (moving a widget between lanes changes two lists).
    bool set_all(std::vector<Change> changes);

    // Called when this one setting changes, whoever changed it (CFG-06).
    sigc::connection connect(std::string_view key, sigc::slot<void()> slot);

    // Emitted after any change, with the keys that changed.
    [[nodiscard]] sigc::signal<void(const std::vector<std::string>&)>& signal_changed() { return signal_changed_; }

    // Emitted when problems() changes. The shell turns new problems into a toast (CFG-03).
    [[nodiscard]] sigc::signal<void()>& signal_problems_changed() { return signal_problems_changed_; }

    // Emitted when a background write fails; the argument says why. The snapshot is
    // re-read from the file afterwards, so the UI falls back to what is really stored.
    [[nodiscard]] sigc::signal<void(const std::string&)>& signal_write_failed() { return signal_write_failed_; }

    // True while a write or a reload is still in flight. For tests and for shutdown.
    [[nodiscard]] bool busy() const;

  private:
    void watch_directory(const std::filesystem::path& directory, const std::string& name);
    void schedule_reload();
    void start_reload();
    void finish_reload(LoadResult result);
    void finish_write(const WriteResult& result);
    void apply_load(LoadResult result);
    void apply_snapshot(Snapshot next);

    std::filesystem::path file_;
    Snapshot snapshot_;
    std::vector<Problem> problems_;
    bool broken_ = false;

    int pending_writes_ = 0;
    int pending_reloads_ = 0;
    sigc::connection debounce_;
    std::vector<Glib::RefPtr<Gio::FileMonitor>> monitors_;

    std::map<std::string, sigc::signal<void()>, std::less<>> key_signals_;
    sigc::signal<void(const std::vector<std::string>&)> signal_changed_;
    sigc::signal<void()> signal_problems_changed_;
    sigc::signal<void(const std::string&)> signal_write_failed_;

    GMainContext* context_;       // The main loop's context; results are delivered to it.
    std::shared_ptr<bool> alive_; // Lets late results notice that the Store is gone.
    std::unique_ptr<SerialWorker> worker_;
  };

} // namespace shelly::config
