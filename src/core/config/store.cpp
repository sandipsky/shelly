#include "core/config/store.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/serial_worker.hpp"

#include <functional>
#include <glib.h>
#include <glibmm/error.h>
#include <glibmm/main.h>
#include <utility>

namespace shelly::config {

  namespace {

    namespace fs = std::filesystem;

    constexpr log::Domain kLog{"config"};

    fs::path resolved_target(const fs::path& file) {
      std::error_code error;
      if (fs::is_symlink(file, error)) {
        const fs::path resolved = fs::canonical(file, error);
        if (!error) {
          return resolved;
        }
      }
      return file;
    }

  } // namespace

  Store::Store(fs::path file)
      : file_(std::move(file)), context_(g_main_context_ref_thread_default()), alive_(std::make_shared<bool>(true)),
        worker_(std::make_unique<SerialWorker>()) {}

  Store::~Store() {
    debounce_.disconnect();
    monitors_.clear();
    // Finishes the writes already accepted, then stops. Results that arrive after this
    // point find `alive_` gone and do nothing.
    worker_.reset();
    alive_.reset();
    g_main_context_unref(context_);
  }

  void Store::load() { apply_load(load_file(file_)); }

  void Store::watch() {
    if (!monitors_.empty()) {
      return;
    }

    const fs::path directory = file_.parent_path();
    std::error_code error;
    if (fs::create_directories(directory, error)) {
      fs::permissions(directory, fs::perms::owner_all, error);
    }

    // The directory is watched, not the file: writers replace the file by renaming a
    // new one over it, and a watch on the old inode would go quiet after the first write.
    watch_directory(directory, file_.filename().string());

    // A config file that is a symlink changes where the link points.
    const fs::path target = resolved_target(file_);
    if (target != file_) {
      watch_directory(target.parent_path(), target.filename().string());
    }
  }

  void Store::watch_directory(const fs::path& directory, const std::string& name) {
    try {
      const Glib::RefPtr<Gio::File> location = Gio::File::create_for_path(directory.string());
      Glib::RefPtr<Gio::FileMonitor> monitor = location->monitor_directory(Gio::FileMonitorFlags::WATCH_MOVES);
      // GIO holds back repeated change events for a file (800 ms by default). The
      // debounce below already merges bursts, and CFG-06 wants changes visible sooner.
      monitor->set_rate_limit(0);
      monitor->signal_changed().connect([this, name](
                                            const Glib::RefPtr<Gio::File>& changed,
                                            const Glib::RefPtr<Gio::File>& other, Gio::FileMonitor::Event
                                        ) {
        const bool ours = (changed && changed->get_basename() == name) || (other && other->get_basename() == name);
        if (ours) {
          schedule_reload();
        }
      });
      monitors_.push_back(std::move(monitor));
      kLog.debug("watching {} for changes to {}", directory.string(), name);
    } catch (const Glib::Error& error) {
      kLog.warning("cannot watch {}: {}. Changes to the config need a restart.", directory.string(), error.what());
    }
  }

  bool Store::busy() const { return pending_writes_ > 0 || pending_reloads_ > 0 || debounce_.connected(); }

  // ---- Writes ----------------------------------------------------------------------------------

  bool Store::set(std::string_view key, Value value) {
    std::vector<Change> changes;
    changes.push_back(Change{std::string{key}, std::move(value)});
    return set_all(std::move(changes));
  }

  bool Store::reset(std::string_view key) {
    std::vector<Change> changes;
    changes.push_back(Change{std::string{key}, std::nullopt});
    return set_all(std::move(changes));
  }

  bool Store::set_all(std::vector<Change> changes) {
    if (changes.empty()) {
      return true;
    }

    Snapshot next = snapshot_;
    for (Change& change : changes) {
      const Setting* setting = Schema::instance().find(change.key);
      if (setting == nullptr || setting->is_field()) {
        // A member of a family (NOT-02): one of its fields, or the whole table, removed.
        const std::optional<MemberKey> member = Schema::instance().find_member(change.key);
        if (!member || (member->setting == nullptr && change.value)) {
          kLog.error("refusing to write '{}': it is not a config key", change.key);
          return false;
        }
        if (member->setting == nullptr) {
          next.remove_member(member->family->key, member->name);
          continue;
        }
        if (!change.value) {
          next.set_member_field(*member, member->setting->fallback);
          continue;
        }
        Checked checked = check_value(*member->setting, std::move(*change.value));
        if (checked.outcome == Checked::Outcome::Rejected) {
          kLog.error("refusing to write {}: {}", change.key, checked.message);
          return false;
        }
        next.set_member_field(*member, checked.value);
        change.value = std::move(checked.value);
        continue;
      }
      if (!change.value) {
        next.set(change.key, setting->fallback);
        continue;
      }
      Checked checked = check_value(*setting, std::move(*change.value));
      if (checked.outcome == Checked::Outcome::Rejected) {
        kLog.error("refusing to write {}: {}", change.key, checked.message);
        return false;
      }
      next.set(change.key, checked.value);
      change.value = std::move(checked.value);
    }
    normalize(next);

    // Live in this process straight away (CFG-06); the file follows.
    apply_snapshot(std::move(next));

    ++pending_writes_;
    worker_->post([this, context = context_, alive = std::weak_ptr<bool>{alive_}, file = file_,
                   changes = std::move(changes)] {
      WriteResult result = write_changes(file, changes);
      post_to_main_context(context, [this, alive, result = std::move(result)] {
        if (!alive.expired()) {
          finish_write(result);
        }
      });
    });
    return true;
  }

  void Store::finish_write(const WriteResult& result) {
    --pending_writes_;
    if (!result.ok) {
      kLog.error("cannot save the config: {}", result.error);
      signal_write_failed_.emit(result.error);
    }
    if (pending_writes_ == 0) {
      // Settle on what the file really holds: it may carry the other process's changes,
      // or lack ours if the write failed.
      schedule_reload();
    }
  }

  // ---- Reloads ---------------------------------------------------------------------------------

  void Store::schedule_reload() {
    debounce_.disconnect();
    debounce_ = Glib::signal_timeout().connect(
        [this] {
          start_reload();
          return false;
        },
        kDebounceMs
    );
  }

  void Store::start_reload() {
    ++pending_reloads_;
    worker_->post([this, context = context_, alive = std::weak_ptr<bool>{alive_}, file = file_] {
      // The shared_ptr only moves the result into a copyable std::function.
      auto result = std::make_shared<LoadResult>(load_file(file));
      post_to_main_context(context, [this, alive, result] {
        if (!alive.expired()) {
          finish_reload(std::move(*result));
        }
      });
    });
  }

  void Store::finish_reload(LoadResult result) {
    --pending_reloads_;
    if (pending_writes_ > 0) {
      // This read may predate a change made here that is not on disk yet. Applying it
      // would flick the setting back. The last write schedules a fresh reload.
      return;
    }
    apply_load(std::move(result));
  }

  void Store::apply_load(LoadResult result) {
    for (const Problem& problem : result.problems) {
      const std::string text = format_problem(problem, file_);
      // Once per distinct problem, not once per reload (NFR-07).
      if (problem.severity == Problem::Severity::Error) {
        kLog.error_once(text, text);
      } else {
        kLog.warning_once(text, text);
      }
    }

    const bool broken = !result.parsed;
    if (result.parsed) {
      apply_snapshot(std::move(result.snapshot));
    } else if (!broken_) {
      kLog.warning("{} cannot be read; keeping the last good configuration", file_.string());
    }

    if (broken != broken_ || result.problems != problems_) {
      broken_ = broken;
      problems_ = std::move(result.problems);
      signal_problems_changed_.emit();
    }
  }

  void Store::apply_snapshot(Snapshot next) {
    const std::vector<std::string> keys = snapshot_.changed_keys(next);
    if (keys.empty()) {
      return;
    }
    snapshot_ = std::move(next);

    for (const std::string& key : keys) {
      const auto found = key_signals_.find(key);
      if (found != key_signals_.end()) {
        found->second.emit();
      }
    }
    signal_changed_.emit(keys);
  }

  sigc::connection Store::connect(std::string_view key, sigc::slot<void()> slot) {
    if (Schema::instance().find(key) == nullptr && Schema::instance().find_family(key) == nullptr) {
      kLog.error("connect: '{}' is not a config key", key);
      return {};
    }
    auto found = key_signals_.find(key);
    if (found == key_signals_.end()) {
      found = key_signals_.emplace(std::string{key}, sigc::signal<void()>{}).first;
    }
    return found->second.connect(std::move(slot));
  }

} // namespace shelly::config
