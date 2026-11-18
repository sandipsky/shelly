// Ported from Noctalia v5.5.0, src/shell/wayland/clipboard_service.cpp, and the relative
// times of src/time/time_format.cpp. Copyright (c) 2026 noctalia-dev. MIT licence; see
// THIRD_PARTY_NOTICES.md.

#include "core/clipboard.hpp"

#include <algorithm>
#include <array>
#include <ctime>
#include <format>
#include <nlohmann/json.hpp>
#include <set>

namespace shelly::clipboard {

  namespace {

    using json = nlohmann::json;

    constexpr std::array<std::string_view, 3> kTextTypes = {"text/plain;charset=utf-8", "text/plain", "UTF8_STRING"};
    constexpr std::array<std::string_view, 6> kImageTypes = {
        "image/png", "image/jpeg", "image/jxl", "image/avif", "image/heic", "image/heif",
    };
    constexpr std::string_view kPasswordHint = "x-kde-passwordManagerHint";

    bool offered_type(const std::vector<std::string>& offered, std::string_view mime) {
      return std::ranges::find(offered, mime) != offered.end();
    }

    std::size_t limit_for(const Entry& entry) { return entry.is_text() ? kMaxTextBytes : kMaxImageBytes; }

  } // namespace

  std::optional<std::string> choose_mime(const std::vector<std::string>& offered) {
    for (const std::string_view mime : kTextTypes) {
      if (offered_type(offered, mime)) {
        return std::string{mime};
      }
    }
    // Only when no text type is offered.
    for (const std::string_view mime : kImageTypes) {
      if (offered_type(offered, mime)) {
        return std::string{mime};
      }
    }
    return std::nullopt;
  }

  bool is_text_mime(std::string_view mime) { return std::ranges::find(kTextTypes, mime) != kTextTypes.end(); }

  bool is_sensitive(const std::vector<std::string>& offered) { return offered_type(offered, kPasswordHint); }

  bool is_blank_text(std::string_view text) {
    return std::ranges::all_of(text, [](char c) {
      return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v' || c == '\0';
    });
  }

  std::string text_preview(std::string_view text) {
    std::size_t cut = std::min(text.size(), kPreviewBytes);
    // Back to the start of a UTF-8 sequence when the cut falls inside one.
    if (cut < text.size()) {
      while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0U) == 0x80U) {
        --cut;
      }
    }
    std::string preview(text.substr(0, cut));
    for (char& c : preview) {
      if (c == '\n' || c == '\r' || c == '\t') {
        c = ' ';
      }
    }
    return preview;
  }

  bool payload_looks_complete(std::string_view mime, std::string_view data) {
    if (mime == "image/png") {
      // The IEND chunk: length, type, CRC.
      return data.size() >= 12 && data.substr(data.size() - 8, 4) == "IEND";
    }
    if (mime == "image/jpeg") {
      return data.size() >= 2
          && static_cast<unsigned char>(data[data.size() - 2]) == 0xFF
          && static_cast<unsigned char>(data.back()) == 0xD9;
    }
    if (mime == "image/gif") {
      return !data.empty() && data.back() == 0x3B;
    }
    return true;
  }

  std::vector<std::string> offer_types(std::string_view data_mime) {
    std::vector<std::string> types = {std::string{data_mime}};
    if (is_text_mime(data_mime)) {
      for (const std::string_view mime : {kTextTypes[0], kTextTypes[1]}) {
        if (mime != data_mime) {
          types.emplace_back(mime);
        }
      }
    }
    return types;
  }

  std::string make_id(std::int64_t now_ms, std::uint64_t counter) { return std::format("{}-{}", now_ms, counter); }

  bool valid_id(std::string_view id) {
    return !id.empty() && id.size() <= 128 && std::ranges::all_of(id, [](char c) {
      return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
  }

  // ---- History ---------------------------------------------------------------------------

  const Entry* History::find(std::string_view id) const {
    const auto found = std::ranges::find(entries_, id, &Entry::id);
    return found != entries_.end() ? &*found : nullptr;
  }

  std::size_t History::first_unpinned() const {
    const auto found = std::ranges::find_if(entries_, [](const Entry& entry) { return !entry.pinned; });
    return static_cast<std::size_t>(found - entries_.begin());
  }

  void History::erase_at(std::size_t index) {
    removed_.push_back(entries_[index].id);
    entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(index));
  }

  void History::set_max_entries(std::size_t max_entries) {
    max_entries_ = max_entries;
    trim();
  }

  bool History::duplicate_of_existing(const Entry& entry) const {
    const auto same = [&entry](const Entry& other) {
      return other.size == entry.size
          && other.sha256 == entry.sha256
          && (other.data_mime == entry.data_mime || (other.is_text() && entry.is_text()));
    };
    bool newest_unpinned_seen = false;
    for (const Entry& other : entries_) {
      if (other.pinned) {
        if (same(other)) {
          return true;
        }
        continue;
      }
      // Only the newest unpinned entry is compared: A, B, A gives three entries.
      if (!newest_unpinned_seen) {
        newest_unpinned_seen = true;
        if (same(other)) {
          return true;
        }
      }
    }
    return false;
  }

  History::Added History::add(Entry entry) {
    if (duplicate_of_existing(entry)) {
      return Added::Duplicate;
    }
    entry.pinned = false;
    entries_.insert(entries_.begin() + static_cast<std::ptrdiff_t>(first_unpinned()), std::move(entry));
    trim();
    return Added::Added;
  }

  void History::promote(std::string_view id, std::int64_t now_ms) {
    const auto found = std::ranges::find(entries_, id, &Entry::id);
    if (found == entries_.end() || found->pinned) {
      return;
    }
    Entry entry = std::move(*found);
    entries_.erase(found);
    entry.captured_ms = now_ms;
    entries_.insert(entries_.begin() + static_cast<std::ptrdiff_t>(first_unpinned()), std::move(entry));
  }

  void History::set_pinned(std::string_view id, bool pinned) {
    const auto found = std::ranges::find(entries_, id, &Entry::id);
    if (found == entries_.end()) {
      return;
    }
    Entry entry = std::move(*found);
    entries_.erase(found);
    entry.pinned = pinned;
    const std::size_t at = pinned ? 0 : first_unpinned();
    entries_.insert(entries_.begin() + static_cast<std::ptrdiff_t>(at), std::move(entry));
    if (!pinned) {
      trim();
    }
  }

  void History::remove(std::string_view id) {
    const auto found = std::ranges::find(entries_, id, &Entry::id);
    if (found != entries_.end()) {
      erase_at(static_cast<std::size_t>(found - entries_.begin()));
    }
  }

  void History::clear(bool keep_pinned) {
    for (std::size_t index = entries_.size(); index-- > 0;) {
      if (!keep_pinned || !entries_[index].pinned) {
        erase_at(index);
      }
    }
  }

  void History::reset(std::vector<Entry> entries) {
    for (const Entry& entry : entries_) {
      removed_.push_back(entry.id);
    }
    entries_ = std::move(entries);
    std::erase_if(removed_, [this](const std::string& id) { return find(id) != nullptr; });
  }

  void History::merge_loaded(std::vector<Entry> loaded) {
    std::set<std::string> ids;
    for (const Entry& entry : entries_) {
      ids.insert(entry.id);
    }
    std::size_t pin_at = first_unpinned();
    for (Entry& entry : loaded) {
      if (!ids.insert(entry.id).second) {
        continue;
      }
      if (entry.pinned) {
        entries_.insert(entries_.begin() + static_cast<std::ptrdiff_t>(pin_at), std::move(entry));
        ++pin_at;
      } else {
        entries_.push_back(std::move(entry));
      }
    }
    trim();
  }

  std::vector<std::string> History::take_removed() {
    std::vector<std::string> removed = std::move(removed_);
    removed_.clear();
    return removed;
  }

  // While the last entry is unpinned: too many unpinned entries drops the oldest; too many
  // bytes drops the oldest image first, so a screenshot goes before older text.
  void History::trim() {
    for (;;) {
      if (entries_.empty() || entries_.back().pinned) {
        return;
      }
      std::size_t count = 0;
      std::uint64_t bytes = 0;
      for (const Entry& entry : entries_) {
        if (!entry.pinned) {
          ++count;
          bytes += entry.size;
        }
      }
      if (count > max_entries_) {
        erase_at(entries_.size() - 1);
        continue;
      }
      if (bytes <= kHistoryBudget) {
        return;
      }
      std::size_t victim = entries_.size() - 1;
      for (std::size_t index = entries_.size(); index-- > 0;) {
        if (!entries_[index].pinned && !entries_[index].is_text()) {
          victim = index;
          break;
        }
      }
      erase_at(victim);
    }
  }

  // ---- Manifest ----------------------------------------------------------------------------

  std::string to_manifest(const std::vector<Entry>& entries) {
    json list = json::array();
    for (const Entry& entry : entries) {
      list.push_back({
          {"id", entry.id},
          {"mime_types", entry.mime_types},
          {"data_mime_type", entry.data_mime},
          {"text_preview", entry.preview},
          {"byte_size", entry.size},
          {"captured_at_ms", entry.captured_ms},
          {"pinned", entry.pinned},
          {"sha256", entry.sha256},
      });
    }
    // Previews are cut from arbitrary bytes; replace what is not UTF-8 rather than fail.
    return json{{"entries", list}}.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
  }

  std::optional<std::vector<Entry>> parse_manifest(std::string_view text) {
    const json parsed = json::parse(text, nullptr, false);
    if (!parsed.is_object() || !parsed.contains("entries") || !parsed["entries"].is_array()) {
      return std::nullopt;
    }
    std::vector<Entry> pins;
    std::vector<Entry> rest;
    std::set<std::string> ids;
    for (const json& item : parsed["entries"]) {
      if (!item.is_object()) {
        return std::nullopt;
      }
      Entry entry;
      entry.id = item.value("id", std::string{});
      entry.data_mime = item.value("data_mime_type", std::string{});
      entry.preview = item.value("text_preview", std::string{});
      entry.size = item.value("byte_size", std::uint64_t{0});
      entry.captured_ms = item.value("captured_at_ms", std::int64_t{0});
      entry.pinned = item.value("pinned", false);
      entry.sha256 = item.value("sha256", std::string{});
      if (item.contains("mime_types") && item["mime_types"].is_array()) {
        for (const json& mime : item["mime_types"]) {
          if (mime.is_string()) {
            entry.mime_types.push_back(mime.get<std::string>());
          }
        }
      }
      // One bad entry rejects the whole manifest, as in the reference.
      if (!valid_id(entry.id)
          || !ids.insert(entry.id).second
          || entry.data_mime.empty()
          || entry.size == 0
          || entry.size > limit_for(entry)) {
        return std::nullopt;
      }
      (entry.pinned ? pins : rest).push_back(std::move(entry));
    }
    for (Entry& entry : rest) {
      pins.push_back(std::move(entry));
    }
    return pins;
  }

  // ---- Text --------------------------------------------------------------------------------

  std::string relative_time(std::int64_t then_ms, std::int64_t now_ms) {
    const std::int64_t seconds = std::max<std::int64_t>(0, (now_ms - then_ms) / 1000);
    if (seconds < 60) {
      return "just now";
    }
    const std::int64_t minutes = seconds / 60;
    if (minutes < 60) {
      return std::format("{} min ago", minutes);
    }
    const std::int64_t hours = minutes / 60;
    if (hours < 24) {
      return std::format("{} hr ago", hours);
    }
    const std::int64_t days = hours / 24;
    if (days < 7) {
      return days == 1 ? std::string{"1 day ago"} : std::format("{} days ago", days);
    }
    const std::time_t then = static_cast<std::time_t>(then_ms / 1000);
    std::tm local{};
    localtime_r(&then, &local);
    char buffer[64];
    const std::size_t written = std::strftime(buffer, sizeof buffer, "%b %e", &local);
    return std::string(buffer, written);
  }

  std::string format_size(std::uint64_t bytes) {
    if (bytes < 1024) {
      return std::format("{} B", bytes);
    }
    const double kib = static_cast<double>(bytes) / 1024.0;
    if (kib < 1024.0) {
      return std::format("{:.1f} KB", kib);
    }
    const double mib = kib / 1024.0;
    if (mib < 1024.0) {
      return std::format("{:.1f} MB", mib);
    }
    return std::format("{:.1f} GB", mib / 1024.0);
  }

} // namespace shelly::clipboard
