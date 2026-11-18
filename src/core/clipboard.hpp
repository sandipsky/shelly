#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Clipboard history without I/O (CLW-01 to CLW-04; docs/parity/clipboard.md): which type
// of a selection is kept, what history keeps, its order, pins, trimming, and the manifest
// it is stored in. Pure, so it is tested without a display or a compositor.
//
// Ported from Noctalia v5.5.0, src/shell/wayland/clipboard_service.cpp.
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.
namespace shelly::clipboard {

  inline constexpr std::size_t kMiB = 1024 * 1024;
  inline constexpr std::size_t kMaxTextBytes = 4 * kMiB;    // Largest text entry in history.
  inline constexpr std::size_t kMaxImageBytes = 32 * kMiB;  // Largest image entry in history.
  inline constexpr std::size_t kHistoryBudget = 256 * kMiB; // Bytes of unpinned history.
  inline constexpr std::size_t kMaxKeptBytes = 200 * kMiB;  // Largest selection kept for closed apps.
  inline constexpr std::size_t kMaxManifestBytes = 16 * kMiB;
  inline constexpr std::size_t kPreviewBytes = 200;

  // The type to read from a selection: the first text type offered (in the reference's
  // order), else the first image type, else nothing.
  [[nodiscard]] std::optional<std::string> choose_mime(const std::vector<std::string>& offered);

  [[nodiscard]] bool is_text_mime(std::string_view mime);

  // A password manager marks secrets with x-kde-passwordManagerHint (CLW-04).
  [[nodiscard]] bool is_sensitive(const std::vector<std::string>& offered);

  // Text of nothing but spaces, tabs, line breaks, form feeds, vertical tabs and NULs.
  [[nodiscard]] bool is_blank_text(std::string_view text);

  // The first 200 bytes, cut back to a whole UTF-8 sequence, line breaks and tabs as spaces.
  [[nodiscard]] std::string text_preview(std::string_view text);

  // False for a PNG without IEND, a JPEG without FF D9 or a GIF without its trailer: its
  // owner died while sending it. Anything else counts as complete.
  [[nodiscard]] bool payload_looks_complete(std::string_view mime, std::string_view data);

  // The types offered when Shelly sets the selection again: a text type with the plain
  // text types it lacks; an image type alone.
  [[nodiscard]] std::vector<std::string> offer_types(std::string_view data_mime);

  // A storage id: "<ms since the epoch>-<counter>". Valid ids are 1 to 128 of [A-Za-z0-9_-].
  [[nodiscard]] std::string make_id(std::int64_t now_ms, std::uint64_t counter);
  [[nodiscard]] bool valid_id(std::string_view id);

  struct Entry {
    std::string id;
    std::vector<std::string> mime_types; // Every type the source offered.
    std::string data_mime;               // The type stored.
    std::string preview;                 // Text only.
    std::uint64_t size = 0;
    std::int64_t captured_ms = 0; // Capture or last use.
    bool pinned = false;
    std::string sha256; // Of the payload: finds duplicates without reading payloads.

    [[nodiscard]] bool is_text() const { return is_text_mime(data_mime); }

    bool operator==(const Entry&) const = default;
  };

  // The list: pinned entries first (the most recently pinned on top), then unpinned ones,
  // newest first.
  class History {
  public:
    enum class Added { Added, Duplicate };

    [[nodiscard]] const std::vector<Entry>& entries() const { return entries_; }
    [[nodiscard]] const Entry* find(std::string_view id) const;

    // Unpinned entries kept; pins are extra. Trims at once.
    void set_max_entries(std::size_t max_entries);

    // A new capture. A duplicate (the same bytes as a pin or as the newest unpinned
    // entry, and the same type, or text both) is not added. Otherwise it goes on top of
    // the unpinned entries and the history is trimmed; it may itself be trimmed when it
    // alone is over the budget.
    Added add(Entry entry);

    // An unpinned entry used again moves to the top of the unpinned ones, with the time
    // `now_ms`; a pin stays.
    void promote(std::string_view id, std::int64_t now_ms);
    // Pinning moves an entry to the very top; unpinning to the top of the unpinned ones.
    void set_pinned(std::string_view id, bool pinned);
    void remove(std::string_view id);
    // Removes unpinned entries, or everything.
    void clear(bool keep_pinned);
    // Replaces everything (history switched off, or loaded).
    void reset(std::vector<Entry> entries);

    // Entries loaded from disk join behind what was captured since start-up: pins with
    // the pins, the rest after the unpinned entries; a loaded duplicate of an entry
    // already there is skipped. Then the history is trimmed.
    void merge_loaded(std::vector<Entry> loaded);

    // Ids removed since the last call (trimmed, deleted, cleared): their payload files go.
    [[nodiscard]] std::vector<std::string> take_removed();

  private:
    void trim();
    [[nodiscard]] bool duplicate_of_existing(const Entry& entry) const;
    void erase_at(std::size_t index);
    [[nodiscard]] std::size_t first_unpinned() const;

    std::vector<Entry> entries_;
    std::size_t max_entries_ = 100;
    std::vector<std::string> removed_;
  };

  // The manifest, index.json: {"entries": [ ... ]} in list order.
  [[nodiscard]] std::string to_manifest(const std::vector<Entry>& entries);
  // Nothing when the manifest is not usable: not JSON, or an entry with an invalid or
  // repeated id, no type, no size, or a size over its kind's limit (as the reference).
  [[nodiscard]] std::optional<std::vector<Entry>> parse_manifest(std::string_view json);

  // "just now", "5 min ago", "2 hr ago", "3 days ago", then the date.
  [[nodiscard]] std::string relative_time(std::int64_t then_ms, std::int64_t now_ms);
  // "512 B", "1.2 KB", "3.4 MB".
  [[nodiscard]] std::string format_size(std::uint64_t bytes);

} // namespace shelly::clipboard
