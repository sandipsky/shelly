#pragma once

#include <cstdint>
#include <vector>

// Where toasts sit in their stack (NOT-02; docs/parity/notifications.md, "Stacking"): the
// reference's placement rules without any UI, so they can be tested (TEST-01).
//
// Positions are distances from the anchored screen edge: 0 is against it, whichever edge
// that is. A toast that does not fit waits in a queue and comes back, oldest first, when
// room frees.
//
// Ported from the reference's src/shell/notification/notification_toast.cpp (placement,
// collapse, max_visible), Noctalia 5.5.0, Copyright (c) 2026 noctalia-dev, MIT licence.
namespace shelly::notifications {

  class ToastStack {
  public:
    struct Options {
      int gap = 8;                 // Between toasts.
      int available = 0;           // Length of the stack's room; 0 means none yet.
      bool newest_on_edge = false; // newest_on_edge
      bool collapse = true;        // collapse_on_dismiss
      int max_visible = 0;         // max_visible; 0 is as many as fit.
    };

    struct Entry {
      std::uint32_t id = 0;
      std::uint64_t order = 0; // Arrival: larger is newer.
      int height = 0;
      int position = -1; // -1 while queued.

      [[nodiscard]] bool placed() const { return position >= 0; }
    };

    // What one call changed, so the caller can pause and restart timeouts.
    struct Changes {
      std::vector<std::uint32_t> shown;  // Placed now, after waiting (or new).
      std::vector<std::uint32_t> queued; // Moved off screen to wait.

      [[nodiscard]] bool empty() const { return shown.empty() && queued.empty(); }
    };

    // Re-places everything: options or the room changed.
    Changes set_options(const Options& options);
    [[nodiscard]] const Options& options() const { return options_; }

    // A new toast; placed when it fits, else queued.
    Changes add(std::uint32_t id, int height);
    // A toast left the stack.
    Changes remove(std::uint32_t id);
    // A toast's content changed its height.
    Changes resize(std::uint32_t id, int height);
    // While held (the pointer is on the stack) nothing moves; releasing collapses.
    Changes hold(bool held);

    [[nodiscard]] const std::vector<Entry>& entries() const { return entries_; }
    [[nodiscard]] const Entry* find(std::uint32_t id) const;
    [[nodiscard]] bool empty() const { return entries_.empty(); }

  private:
    [[nodiscard]] int first_fit(int height) const;
    void collapse(Changes& changes);
    void enforce_max(Changes& changes);
    void reveal(Changes& changes);
    void queue(Entry& entry, Changes& changes);
    void place(Entry& entry, int position, Changes& changes);
    [[nodiscard]] int placed_count() const;
    [[nodiscard]] bool fits(int position, int height) const;

    Options options_;
    std::vector<Entry> entries_;
    std::uint64_t next_order_ = 1;
    bool held_ = false;
  };

} // namespace shelly::notifications
