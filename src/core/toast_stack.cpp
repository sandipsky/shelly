#include "core/toast_stack.hpp"

#include <algorithm>
#include <map>

namespace shelly::notifications {

  namespace {

    // Which toasts were placed before a change, so the change can be reported as a whole.
    using Before = std::map<std::uint32_t, bool>;

    Before snapshot(const std::vector<ToastStack::Entry>& entries) {
      Before before;
      for (const ToastStack::Entry& entry : entries) {
        before.emplace(entry.id, entry.placed());
      }
      return before;
    }

    ToastStack::Changes diff(const Before& before, const std::vector<ToastStack::Entry>& entries) {
      ToastStack::Changes changes;
      for (const ToastStack::Entry& entry : entries) {
        const auto was = before.find(entry.id);
        const bool known = was != before.end();
        const bool was_placed = known && was->second;
        if (entry.placed() && !was_placed) {
          changes.shown.push_back(entry.id);
        } else if (!entry.placed() && (was_placed || !known)) {
          changes.queued.push_back(entry.id);
        }
      }
      return changes;
    }

  } // namespace

  const ToastStack::Entry* ToastStack::find(std::uint32_t id) const {
    const auto found = std::ranges::find(entries_, id, &Entry::id);
    return found == entries_.end() ? nullptr : &*found;
  }

  bool ToastStack::fits(int position, int height) const {
    return options_.available <= 0 || position + height <= options_.available;
  }

  int ToastStack::placed_count() const {
    return static_cast<int>(std::ranges::count_if(entries_, [](const Entry& entry) { return entry.placed(); }));
  }

  // The first gap from the edge that holds `height`, else after the last toast; -1 when
  // that runs past the room.
  int ToastStack::first_fit(int height) const {
    std::vector<const Entry*> placed;
    for (const Entry& entry : entries_) {
      if (entry.placed()) {
        placed.push_back(&entry);
      }
    }
    std::ranges::sort(placed, {}, [](const Entry* entry) { return entry->position; });
    int candidate = 0;
    for (const Entry* entry : placed) {
      if (candidate + height + options_.gap <= entry->position) {
        break;
      }
      candidate = std::max(candidate, entry->position + entry->height + options_.gap);
    }
    return fits(candidate, height) ? candidate : -1;
  }

  void ToastStack::place(Entry& entry, int position, Changes& /*changes*/) { entry.position = position; }

  void ToastStack::queue(Entry& entry, Changes& /*changes*/) { entry.position = -1; }

  // Packs the placed toasts against the edge in their order: by position, or newest first.
  void ToastStack::collapse(Changes& changes) {
    std::vector<Entry*> placed;
    for (Entry& entry : entries_) {
      if (entry.placed()) {
        placed.push_back(&entry);
      }
    }
    if (options_.newest_on_edge) {
      std::ranges::sort(placed, std::greater{}, [](const Entry* entry) { return entry->order; });
    } else {
      std::ranges::sort(placed, {}, [](const Entry* entry) { return entry->position; });
    }
    int position = 0;
    bool full = false;
    for (Entry* entry : placed) {
      if (full || !fits(position, entry->height)) {
        full = true; // Keep the order: nothing older goes ahead of what did not fit.
        queue(*entry, changes);
        continue;
      }
      place(*entry, position, changes);
      position += entry->height + options_.gap;
    }
  }

  // max_visible: the oldest placed toasts go back to the queue.
  void ToastStack::enforce_max(Changes& changes) {
    if (options_.max_visible <= 0) {
      return;
    }
    while (placed_count() > options_.max_visible) {
      Entry* oldest = nullptr;
      for (Entry& entry : entries_) {
        if (entry.placed() && (oldest == nullptr || entry.order < oldest->order)) {
          oldest = &entry;
        }
      }
      queue(*oldest, changes);
    }
  }

  // Waiting toasts come back oldest first while there is room; the first that does not
  // fit stops the rest, so they keep their order.
  void ToastStack::reveal(Changes& changes) {
    std::vector<Entry*> waiting;
    for (Entry& entry : entries_) {
      if (!entry.placed()) {
        waiting.push_back(&entry);
      }
    }
    std::ranges::sort(waiting, {}, [](const Entry* entry) { return entry->order; });
    for (Entry* entry : waiting) {
      if (options_.max_visible > 0 && placed_count() >= options_.max_visible) {
        return;
      }
      const int position = first_fit(entry->height);
      if (position < 0) {
        return;
      }
      place(*entry, position, changes);
    }
  }

  ToastStack::Changes ToastStack::set_options(const Options& options) {
    const Before before = snapshot(entries_);
    options_ = options;
    Changes changes;
    // Placed toasts keep their order, then the waiting ones in arrival order.
    std::vector<Entry*> order;
    for (Entry& entry : entries_) {
      order.push_back(&entry);
    }
    std::ranges::stable_sort(order, [this](const Entry* a, const Entry* b) {
      if (a->placed() != b->placed()) {
        return a->placed();
      }
      if (a->placed()) {
        return options_.newest_on_edge ? a->order > b->order : a->position < b->position;
      }
      return a->order < b->order;
    });
    int position = 0;
    int count = 0;
    bool full = false;
    for (Entry* entry : order) {
      const bool room = options_.max_visible <= 0 || count < options_.max_visible;
      if (full || !room || !fits(position, entry->height)) {
        full = true;
        queue(*entry, changes);
        continue;
      }
      place(*entry, position, changes);
      position += entry->height + options_.gap;
      ++count;
    }
    return diff(before, entries_);
  }

  ToastStack::Changes ToastStack::add(std::uint32_t id, int height) {
    const Before before = snapshot(entries_);
    Changes changes;
    entries_.push_back(Entry{id, next_order_++, height, -1});
    Entry& entry = entries_.back();
    if (options_.newest_on_edge && !held_) {
      // Against the edge; the others move away from it, newest first.
      place(entry, 0, changes);
      collapse(changes);
    } else {
      const int position = first_fit(height);
      if (position >= 0) {
        place(entries_.back(), position, changes);
      }
    }
    enforce_max(changes);
    if (options_.collapse && !held_) {
      collapse(changes);
    }
    return diff(before, entries_);
  }

  ToastStack::Changes ToastStack::remove(std::uint32_t id) {
    const Before before = snapshot(entries_);
    Changes changes;
    std::erase_if(entries_, [id](const Entry& entry) { return entry.id == id; });
    if (options_.collapse && !held_) {
      collapse(changes);
    }
    reveal(changes);
    return diff(before, entries_);
  }

  ToastStack::Changes ToastStack::resize(std::uint32_t id, int height) {
    const Before before = snapshot(entries_);
    Changes changes;
    const auto found = std::ranges::find(entries_, id, &Entry::id);
    if (found == entries_.end() || found->height == height) {
      return {};
    }
    found->height = height;
    if (found->placed()) {
      if (options_.collapse && !held_) {
        collapse(changes);
      } else if (!fits(found->position, height)) {
        queue(*found, changes);
      } else {
        // A toast it now runs into waits instead.
        const int start = found->position;
        const int end = start + height + options_.gap;
        for (Entry& other : entries_) {
          if (other.id != id && other.placed() && other.position > start && other.position < end) {
            queue(other, changes);
          }
        }
      }
    }
    reveal(changes);
    return diff(before, entries_);
  }

  ToastStack::Changes ToastStack::hold(bool held) {
    const Before before = snapshot(entries_);
    Changes changes;
    held_ = held;
    if (!held_) {
      if (options_.collapse) {
        collapse(changes);
      }
      reveal(changes);
    }
    return diff(before, entries_);
  }

} // namespace shelly::notifications
