#pragma once

#include "core/config/snapshot.hpp"

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <set>
#include <sigc++/signal.h>
#include <string>
#include <string_view>
#include <vector>

// The pure part of the notification feature (NOT-01 to NOT-07; docs/parity/notifications.md):
// what a notification is, how the reference cleans what applications send, the per-sender
// filters, and the manager that keeps live notifications and their history. No D-Bus, no
// files, no clock of its own: the notification service drives it. Unit-tested (TEST-01).
//
// Ported from the reference's src/notification/notification_manager.cpp,
// notification_filter.cpp, notification_display_name.cpp, src/dbus/notification/
// notification_service.cpp and lib/util/string_utils.h (sanitizeMarkup), Noctalia 5.5.0,
// Copyright (c) 2026 noctalia-dev, MIT licence (THIRD_PARTY_NOTICES.md).
namespace shelly::notifications {

  enum class Urgency : std::uint8_t { Low = 0, Normal = 1, Critical = 2 };

  // org.freedesktop.Notifications close reasons.
  enum class CloseReason : std::uint32_t { Expired = 1, Dismissed = 2, ClosedByCall = 3 };

  // External: sent over D-Bus. Internal: Shelly's own (config problems, network messages);
  // toast-only, never in history.
  enum class Origin : std::uint8_t { External, Internal };

  // Respect: hidden while Do Not Disturb is on. Bypass: a filter's bypass_dnd.
  enum class DndPolicy : std::uint8_t { Respect, Bypass };

  // What a toast hears about a notification.
  enum class Event { Added, Updated, Closed };

  // expire_timeout -1 means this (the reference's kDefaultNotificationTimeout).
  inline constexpr std::int32_t kDefaultTimeoutMs = 6000;
  // Action pairs kept per notification.
  inline constexpr std::size_t kMaxActions = 6;
  // History entries kept.
  inline constexpr std::size_t kMaxHistory = 100;
  // Strings from applications are cut to this many bytes.
  inline constexpr std::size_t kMaxTextBytes = 1024;
  // A same-content notification within this long of a live one is a duplicate.
  inline constexpr std::int64_t kDuplicateWindowMs = 1000;

  inline constexpr std::string_view kDefaultAction = "default";
  inline constexpr std::string_view kInlineReplyAction = "inline-reply";

  // Pixels from an image hint, or decoded from a file: 8 bits per sample, RGB or RGBA.
  struct Image {
    int width = 0;
    int height = 0;
    int row_stride = 0;
    bool has_alpha = true;
    int bits_per_sample = 8;
    int channels = 4;
    std::vector<std::uint8_t> data;
    std::string file; // Where history keeps it on disk; empty while it is only in memory.

    // Whether the pixels can be shown: 8 bits, RGBA or RGB, and enough data.
    [[nodiscard]] bool usable() const;
    bool operator==(const Image&) const = default;
  };

  struct Notification {
    std::uint32_t id = 0;
    Origin origin = Origin::External;
    DndPolicy dnd = DndPolicy::Respect;
    bool transient = false;
    std::string app_name;
    std::string summary;
    std::string body;                            // Markup removed (sanitize_markup).
    std::string sender;                          // The D-Bus unique name of the client; empty for internal ones.
    std::int32_t timeout_ms = kDefaultTimeoutMs; // 0: until dismissed.
    Urgency urgency = Urgency::Normal;
    std::vector<std::string> actions; // key, label, key, label, ...
    std::string icon;                 // A path, a file:// URL or an icon-theme name; empty for none.
    bool icon_is_app_icon = false;
    std::optional<Image> image;
    std::string category;
    std::string desktop_entry;
    std::string glyph; // Internal notifications: a Tabler glyph name in place of an icon.
    // The sender's "suppress-sound" hint (SND-16).
    bool suppress_sound = false;

    std::int64_t received_ms = 0;          // Steady clock.
    std::optional<std::int64_t> expiry_ms; // Steady clock; nothing while it does not expire.
    std::int64_t received_wall_ms = 0;     // Unix time in ms, for the history.

    [[nodiscard]] bool has_action(std::string_view key) const;
    // An action other than "default" and "inline-reply" with a non-empty key.
    [[nodiscard]] bool has_invokable_actions() const;
  };

  // What arrives to be shown: from Notify, or from Shelly itself.
  struct Request {
    std::uint32_t replaces_id = 0;
    Origin origin = Origin::External;
    bool transient = false;
    std::string app_name;
    std::string summary;
    std::string body;
    std::string sender;
    std::int32_t timeout_ms = kDefaultTimeoutMs; // Already normalised (normalize_timeout).
    Urgency urgency = Urgency::Normal;
    std::vector<std::string> actions;
    std::string icon;
    bool icon_is_app_icon = false;
    std::optional<Image> image;
    std::string category;
    std::string desktop_entry;
    std::string glyph;
    bool suppress_sound = false;
  };

  struct HistoryEntry {
    Notification notification;
    bool active = true; // The notification is still live.
    bool seen = false;
    std::optional<CloseReason> close_reason;
    std::uint64_t serial = 0;
  };

  // ---- What applications send ----------------------------------------------------------------

  // At most `max_bytes`, cut at a character boundary.
  [[nodiscard]] std::string truncate_utf8(std::string_view text, std::size_t max_bytes = kMaxTextBytes);

  // The reference's sanitizeMarkup: removes <b> <i> <u> <a href=…> </a> <img src=…> and
  // their closing tags, turns every <br> form into a line break, decodes &lt; &gt; &amp;
  // &quot; &apos;, and leaves anything else as written.
  [[nodiscard]] std::string sanitize_markup(std::string_view text);

  // Drops blank lines at the start, as toasts and the history show text.
  [[nodiscard]] std::string trim_leading_blank_lines(std::string_view text);

  // expire_timeout: 0 stays, below 0 is the default, above 0 as given.
  [[nodiscard]] constexpr std::int32_t normalize_timeout(std::int32_t timeout) {
    if (timeout == 0) {
      return 0;
    }
    return timeout < 0 ? kDefaultTimeoutMs : timeout;
  }

  // Pairs with an empty key are dropped; a blank label becomes "Action"; texts are cut.
  [[nodiscard]] std::vector<std::string> sanitize_actions(const std::vector<std::string>& actions);

  // The urgency hint's byte; anything but 0, 1 and 2 is normal.
  [[nodiscard]] Urgency urgency_from_byte(std::int64_t value);

  // Display names for identifiers such as "org.gnome.Nautilus" or "telegram-desktop".
  [[nodiscard]] bool looks_like_technical_id(std::string_view name);
  [[nodiscard]] std::string prettify_identifier(std::string value);
  // A desktop entry key as the hint gives it ("firefox.desktop", "/usr/share/…/x.desktop")
  // reduced to its id ("firefox").
  [[nodiscard]] std::string normalize_desktop_key(std::string_view key);

  // ---- Filters (NOT-07) --------------------------------------------------------------------------

  // One [notification.filter.<name>] (docs/parity/notifications.md, Settings).
  struct Filter {
    std::string name;
    bool enabled = true;
    std::string match;         // Lower-cased and trimmed.
    std::string match_content; // As written.
    bool show_toast = true;
    bool save_history = true;
    bool bypass_dnd = false;
    bool allow_permanent = true;
    std::optional<std::int32_t> override_duration_ms;
    std::set<Urgency> allowed_urgencies; // Empty: all.

    // match_content, compiled once; null when empty. An invalid pattern never matches.
    std::shared_ptr<const std::regex> pattern;
    bool pattern_invalid = false;
  };

  struct FilterFields {
    std::string_view app_name;
    std::string_view category;
    std::string_view desktop_entry;
    std::string_view summary;
    std::string_view body;
  };

  struct Verdict {
    bool matched = false;
    bool show_toast = true;
    bool save_history = true;
    bool bypass_dnd = false;
    bool allow_permanent = true;
    std::optional<std::int32_t> override_duration_ms;
    std::set<Urgency> allowed_urgencies;
  };

  // The filter's token against the app name (equal or contained), the desktop entry and
  // the category (equal), all ignoring case.
  [[nodiscard]] bool matches_token(std::string_view token, const FilterFields& fields);
  // The first enabled filter that matches decides; none matching allows everything.
  [[nodiscard]] Verdict resolve(const std::vector<Filter>& filters, const FilterFields& fields);
  // "low", "normal", "critical", any case; unknown words are ignored. All three is empty.
  [[nodiscard]] std::set<Urgency> parse_urgencies(const std::vector<std::string>& words);
  // A filter from its config table; the pattern is compiled here.
  [[nodiscard]] Filter filter_from_member(const config::Member& member);
  // The filters as the config holds them: in `order`, then the rest by name.
  [[nodiscard]] std::vector<Filter>
  filters_from_config(const std::vector<config::Member>& members, const std::vector<std::string>& order);

  // ---- The manager -------------------------------------------------------------------------------

  // Live notifications and the history, with the reference's rules: replacement,
  // duplicates, expiry, filters, Do Not Disturb, unread state, retention. Times come from
  // the clocks it is given, so tests can move them.
  class Manager {
  public:
    struct Clocks {
      std::function<std::int64_t()> steady_ms; // Monotonic.
      std::function<std::int64_t()> wall_ms;   // Unix time.
    };

    explicit Manager(Clocks clocks);

    // Adds a notification, or updates the live one `replaces_id` names. Returns its id;
    // a suppressed or duplicate notification still gets one.
    std::uint32_t add(Request request);

    // Closes a live notification. False when there is none of that id.
    bool close(std::uint32_t id, CloseReason reason);

    // Invokes an action of a live notification, or of an expired one whose close is held
    // back (from history). Then dismisses it unless `close_after` is false.
    bool invoke_action(std::uint32_t id, const std::string& key, bool close_after = true);
    // Sends an inline reply (non-blank) and dismisses.
    bool reply(std::uint32_t id, const std::string& text);

    // Closes every notification whose time is up (reason Expired).
    void process_expired();
    // Milliseconds until the next expiry; nothing when none is due.
    [[nodiscard]] std::optional<std::int64_t> next_expiry_in_ms() const;

    // A hovered or queued toast keeps its notification alive.
    void pause_expiry(std::uint32_t id);
    // `remaining_ms` from now; nothing restarts the full timeout.
    void resume_expiry(std::uint32_t id, std::optional<std::int64_t> remaining_ms = std::nullopt);

    [[nodiscard]] const std::deque<Notification>& live() const { return live_; }
    [[nodiscard]] const Notification* find(std::uint32_t id) const;
    [[nodiscard]] const std::deque<HistoryEntry>& history() const { return history_; }
    [[nodiscard]] const HistoryEntry* find_history(std::uint32_t id) const;
    // Whether this expired notification's NotificationClosed is held back (its actions
    // can still be invoked from history).
    [[nodiscard]] bool has_pending_close(std::uint32_t id) const { return pending_close_.contains(id); }

    // Removes one history entry; a live notification stays live.
    void remove_history(std::uint32_t id);
    void clear_history();

    void set_filters(std::vector<Filter> filters) { filters_ = std::move(filters); }
    void set_keep_dismissed(bool keep) { keep_dismissed_ = keep; }
    void set_retention_hours(int hours);
    // Drops inactive entries older than the retention period. The service calls it every minute.
    void apply_retention();

    void set_dnd(bool enabled);
    [[nodiscard]] bool dnd() const { return dnd_; }

    [[nodiscard]] bool has_unread() const;
    [[nodiscard]] int unread_count() const;
    void mark_all_seen();
    // While the history is on screen, new entries arrive already seen.
    void set_history_shown(bool shown) { history_shown_ = shown; }

    // Sends every held-back close as Expired: at shutdown.
    void flush_pending_closes();

    // History read from disk, merged in front of anything received since start.
    void load_history(std::deque<HistoryEntry> entries, std::uint32_t next_id, std::uint64_t serial);
    [[nodiscard]] std::uint32_t next_id() const { return next_id_; }
    [[nodiscard]] std::uint64_t serial() const { return serial_; }

    // A toast should show, change or go.
    [[nodiscard]] sigc::signal<void(const Notification&, Event)>& signal_event() { return signal_event_; }
    // NotificationClosed for the D-Bus client.
    [[nodiscard]] sigc::signal<void(std::uint32_t, CloseReason, const std::string&)>& signal_closed() {
      return signal_closed_;
    }
    // ActionInvoked (or, internal, an action to run in the shell): id, key, sender, origin.
    [[nodiscard]] sigc::signal<void(std::uint32_t, const std::string&, const std::string&, Origin)>& signal_action() {
      return signal_action_;
    }
    // NotificationReplied: id, text, sender.
    [[nodiscard]] sigc::signal<void(std::uint32_t, const std::string&, const std::string&)>& signal_reply() {
      return signal_reply_;
    }
    // The history changed (to save, and for the panel).
    [[nodiscard]] sigc::signal<void()>& signal_history_changed() { return signal_history_changed_; }
    // Do Not Disturb or the unread state changed (for the widget).
    [[nodiscard]] sigc::signal<void()>& signal_state() { return signal_state_; }

  private:
    struct Dispatch {
      bool suppress = false; // No toast, no history.
      bool show_toast = true;
      bool save_history = true;
      bool bypass_dnd = false;
      bool allow_permanent = true;
      std::optional<std::int32_t> override_duration_ms;
    };

    [[nodiscard]] Dispatch dispatch_for(const Request& request) const;
    [[nodiscard]] bool keeps_history(const Notification& notification) const;
    void upsert_history(const Notification& notification);
    void mark_closed(std::uint32_t id, CloseReason reason);
    void erase_history(std::uint32_t id, std::optional<CloseReason> reason);
    void emit_pending_close(std::uint32_t id, CloseReason reason);
    void dismiss_after_invoke(std::uint32_t id);
    [[nodiscard]] const Notification* invokable(std::uint32_t id) const;
    void history_changed(bool unread_before);

    Clocks clocks_;
    std::deque<Notification> live_;
    std::deque<HistoryEntry> history_;
    std::set<std::uint32_t> suppressed_;
    std::map<std::uint32_t, std::string> pending_close_; // id -> sender
    std::vector<Filter> filters_;
    bool keep_dismissed_ = true;
    int retention_hours_ = 0;
    bool dnd_ = false;
    bool history_shown_ = false;
    std::uint32_t next_id_ = 1;
    std::uint64_t serial_ = 0;

    sigc::signal<void(const Notification&, Event)> signal_event_;
    sigc::signal<void(std::uint32_t, CloseReason, const std::string&)> signal_closed_;
    sigc::signal<void(std::uint32_t, const std::string&, const std::string&, Origin)> signal_action_;
    sigc::signal<void(std::uint32_t, const std::string&, const std::string&)> signal_reply_;
    sigc::signal<void()> signal_history_changed_;
    sigc::signal<void()> signal_state_;
  };

  // ---- The history file (NOT-05) ----------------------------------------------------------------

  struct HistoryFile {
    std::deque<HistoryEntry> entries;
    std::uint32_t next_id = 1;
    std::uint64_t serial = 0;
  };

  // notification_history.json, the reference's plaintext layout (version 2). Images are
  // named by Image::file; their pixels live in separate files the caller writes.
  [[nodiscard]] std::string history_to_json(const HistoryFile& file);
  // Nothing when the text is not a history file. Images come back with their size and
  // file name but no pixels; the caller reads those.
  [[nodiscard]] std::optional<HistoryFile> history_from_json(std::string_view text);

  // Whether history keeps this notification at all: external (or internal ones that ask),
  // not low urgency, not transient.
  [[nodiscard]] bool history_tracks(const Notification& notification);

} // namespace shelly::notifications
