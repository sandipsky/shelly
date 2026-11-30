#include "core/notifications.hpp"

#include <algorithm>
#include <cctype>
#include <glib.h>
#include <nlohmann/json.hpp>
#include <ranges>

namespace shelly::notifications {

  namespace {

    bool tag_equals(std::string_view tag, std::string_view expected) {
      if (tag.size() != expected.size()) {
        return false;
      }
      for (std::size_t i = 0; i < tag.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(tag[i])) != std::tolower(static_cast<unsigned char>(expected[i]))) {
          return false;
        }
      }
      return true;
    }

    bool tag_starts_with(std::string_view tag, std::string_view prefix) {
      return tag.size() >= prefix.size() && tag_equals(tag.substr(0, prefix.size()), prefix);
    }

    std::string_view trim(std::string_view text) {
      while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())) != 0) {
        text.remove_prefix(1);
      }
      while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0) {
        text.remove_suffix(1);
      }
      return text;
    }

    bool is_blank(std::string_view text) { return trim(text).empty(); }

    // Case-folded, for comparing names written in any script.
    std::string fold(std::string_view text) {
      gchar* folded = g_utf8_casefold(text.data(), static_cast<gssize>(text.size()));
      std::string out = folded != nullptr ? folded : "";
      g_free(folded);
      return out;
    }

    std::string urgency_name(Urgency urgency) {
      switch (urgency) {
      case Urgency::Low:
        return "low";
      case Urgency::Normal:
        return "normal";
      case Urgency::Critical:
        return "critical";
      }
      return "normal";
    }

    Urgency urgency_from_name(std::string_view name) {
      if (name == "low") {
        return Urgency::Low;
      }
      if (name == "critical") {
        return Urgency::Critical;
      }
      return Urgency::Normal;
    }

    std::string reason_name(CloseReason reason) {
      switch (reason) {
      case CloseReason::Expired:
        return "expired";
      case CloseReason::Dismissed:
        return "dismissed";
      case CloseReason::ClosedByCall:
        return "closed_by_call";
      }
      return "expired";
    }

    std::optional<CloseReason> reason_from_name(std::string_view name) {
      if (name == "expired") {
        return CloseReason::Expired;
      }
      if (name == "dismissed") {
        return CloseReason::Dismissed;
      }
      if (name == "closed_by_call") {
        return CloseReason::ClosedByCall;
      }
      return std::nullopt;
    }

  } // namespace

  // ---- Notification ------------------------------------------------------------------------------

  bool Image::usable() const {
    if (width <= 0 || height <= 0 || bits_per_sample != 8) {
      return false;
    }
    if (!((channels == 4 && has_alpha) || (channels == 3 && !has_alpha))) {
      return false;
    }
    if (row_stride < width * channels) {
      return false;
    }
    const auto needed = static_cast<std::size_t>(row_stride) * static_cast<std::size_t>(height - 1)
        + static_cast<std::size_t>(width * channels);
    return data.size() >= needed;
  }

  bool Notification::has_action(std::string_view key) const {
    for (std::size_t i = 0; i + 1 < actions.size(); i += 2) {
      if (actions[i] == key) {
        return true;
      }
    }
    return false;
  }

  bool Notification::has_invokable_actions() const {
    for (std::size_t i = 0; i + 1 < actions.size(); i += 2) {
      if (!actions[i].empty()) {
        return true;
      }
    }
    return false;
  }

  bool history_tracks(const Notification& notification) {
    return notification.origin == Origin::External && notification.urgency != Urgency::Low && !notification.transient;
  }

  // ---- What applications send --------------------------------------------------------------------

  std::string truncate_utf8(std::string_view text, std::size_t max_bytes) {
    if (text.size() <= max_bytes) {
      return std::string{text};
    }
    std::size_t end = max_bytes;
    // Back off continuation bytes (10xxxxxx) to the start of the cut character.
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0U) == 0x80U) {
      --end;
    }
    return std::string{text.substr(0, end)};
  }

  std::string sanitize_markup(std::string_view text) {
    const auto is_markup_tag = [](std::string_view tag) {
      tag = trim(tag);
      return tag_equals(tag, "b")
          || tag_equals(tag, "/b")
          || tag_equals(tag, "i")
          || tag_equals(tag, "/i")
          || tag_equals(tag, "u")
          || tag_equals(tag, "/u")
          || tag_equals(tag, "br")
          || tag_equals(tag, "br/")
          || tag_equals(tag, "br /")
          || tag_equals(tag, "/br")
          || tag_starts_with(tag, "a href=")
          || tag_equals(tag, "/a")
          || tag_starts_with(tag, "img src=");
    };

    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
      if (text[i] == '<') {
        const std::size_t close = text.find('>', i + 1);
        if (close != std::string_view::npos) {
          const std::string_view tag = text.substr(i + 1, close - i - 1);
          if (is_markup_tag(tag)) {
            const std::string_view trimmed = trim(tag);
            if (tag_equals(trimmed, "br") || tag_equals(trimmed, "br/") || tag_equals(trimmed, "br /")) {
              out += '\n';
            }
            i = close + 1;
            continue;
          }
        }
      }
      if (text[i] == '&') {
        const std::string_view rest = text.substr(i);
        struct Entity {
          std::string_view name;
          char value;
        };
        constexpr Entity kEntities[] = {
            {"&lt;", '<'}, {"&gt;", '>'}, {"&amp;", '&'}, {"&quot;", '"'}, {"&apos;", '\''},
        };
        bool decoded = false;
        for (const Entity& entity : kEntities) {
          if (rest.starts_with(entity.name)) {
            out += entity.value;
            i += entity.name.size();
            decoded = true;
            break;
          }
        }
        if (decoded) {
          continue;
        }
      }
      out += text[i];
      ++i;
    }
    return out;
  }

  std::string trim_leading_blank_lines(std::string_view text) {
    while (!text.empty()) {
      const std::size_t newline = text.find('\n');
      const std::string_view line = text.substr(0, newline);
      if (!is_blank(line) || newline == std::string_view::npos) {
        break;
      }
      text.remove_prefix(newline + 1);
    }
    if (is_blank(text)) {
      return {};
    }
    return std::string{text};
  }

  std::vector<std::string> sanitize_actions(const std::vector<std::string>& actions) {
    std::vector<std::string> out;
    for (std::size_t i = 0; i + 1 < actions.size(); i += 2) {
      std::string key = truncate_utf8(actions[i]);
      std::string label = truncate_utf8(actions[i + 1]);
      if (key.empty()) {
        continue;
      }
      if (is_blank(label)) {
        label = "Action";
      }
      out.push_back(std::move(key));
      out.push_back(std::move(label));
    }
    return out;
  }

  Urgency urgency_from_byte(std::int64_t value) {
    if (value == 0) {
      return Urgency::Low;
    }
    if (value == 2) {
      return Urgency::Critical;
    }
    return Urgency::Normal;
  }

  bool looks_like_technical_id(std::string_view name) {
    if (name.empty() || name.find(' ') != std::string_view::npos) {
      return false;
    }
    if (name.find('.') != std::string_view::npos) {
      return true;
    }
    bool upper = false;
    bool lower = false;
    for (const char c : name) {
      upper = upper || std::isupper(static_cast<unsigned char>(c)) != 0;
      lower = lower || std::islower(static_cast<unsigned char>(c)) != 0;
    }
    if (!upper && lower) {
      return true;
    }
    return name.find('-') != std::string_view::npos || name.find('_') != std::string_view::npos;
  }

  std::string prettify_identifier(std::string value) {
    for (char& c : value) {
      if (c == '-' || c == '_' || c == '.') {
        c = ' ';
      }
    }
    bool capitalize = true;
    for (char& c : value) {
      if (std::isspace(static_cast<unsigned char>(c)) != 0) {
        capitalize = true;
        continue;
      }
      if (capitalize) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        capitalize = false;
      }
    }
    return value;
  }

  std::string normalize_desktop_key(std::string_view key) {
    std::string out{key};
    constexpr std::string_view kSuffix = ".desktop";
    if (out.ends_with(kSuffix)) {
      out.erase(out.size() - kSuffix.size());
    }
    if (const std::size_t slash = out.find_last_of('/'); slash != std::string::npos) {
      out = out.substr(slash + 1);
    }
    return out;
  }

  // ---- Filters --------------------------------------------------------------------------------------

  bool matches_token(std::string_view token, const FilterFields& fields) {
    const std::string wanted = fold(trim(token));
    if (wanted.empty()) {
      return false;
    }
    const std::string app = fold(trim(fields.app_name));
    const std::string category = fold(trim(fields.category));
    const std::string entry = fold(trim(fields.desktop_entry));
    if (wanted == app || (!category.empty() && wanted == category) || (!entry.empty() && wanted == entry)) {
      return true;
    }
    return !app.empty() && app.find(wanted) != std::string::npos;
  }

  Verdict resolve(const std::vector<Filter>& filters, const FilterFields& fields) {
    for (const Filter& filter : filters) {
      if (!filter.enabled || (filter.match.empty() && filter.match_content.empty())) {
        continue;
      }
      if (!filter.match.empty() && !matches_token(filter.match, fields)) {
        continue;
      }
      if (!filter.match_content.empty()) {
        if (filter.pattern_invalid || !filter.pattern) {
          continue; // An invalid pattern never matches, as in the reference.
        }
        const std::string summary{fields.summary};
        const std::string body{fields.body};
        bool found = false;
        try {
          found = std::regex_search(summary, *filter.pattern) || std::regex_search(body, *filter.pattern);
        } catch (const std::regex_error&) {
          found = false;
        }
        if (!found) {
          continue;
        }
      }
      return Verdict{
          .matched = true,
          .show_toast = filter.show_toast,
          .save_history = filter.save_history,
          .bypass_dnd = filter.bypass_dnd,
          .allow_permanent = filter.allow_permanent,
          .override_duration_ms = filter.override_duration_ms,
          .allowed_urgencies = filter.allowed_urgencies,
      };
    }
    return {};
  }

  std::set<Urgency> parse_urgencies(const std::vector<std::string>& words) {
    std::set<Urgency> out;
    for (const std::string& word : words) {
      const std::string folded = fold(trim(word));
      if (folded == "low") {
        out.insert(Urgency::Low);
      } else if (folded == "normal") {
        out.insert(Urgency::Normal);
      } else if (folded == "critical") {
        out.insert(Urgency::Critical);
      }
    }
    if (out.size() == 3) {
      out.clear();
    }
    return out;
  }

  Filter filter_from_member(const config::Member& member) {
    Filter filter;
    filter.name = member.name;
    filter.enabled = member.get_bool("enabled");
    filter.match = fold(trim(member.get_string("match")));
    filter.match_content = member.get_string("match_content");
    filter.show_toast = member.get_bool("show_toast");
    filter.save_history = member.get_bool("save_history");
    filter.bypass_dnd = member.get_bool("bypass_dnd");
    filter.allow_permanent = member.get_bool("allow_permanent");
    if (member.is_set("override_duration")) {
      filter.override_duration_ms = static_cast<std::int32_t>(member.get_int("override_duration"));
    }
    filter.allowed_urgencies = parse_urgencies(member.get_list("allowed_urgencies"));
    if (!filter.match_content.empty()) {
      try {
        filter.pattern = std::make_shared<const std::regex>(
            filter.match_content, std::regex_constants::ECMAScript | std::regex_constants::icase
        );
      } catch (const std::regex_error&) {
        filter.pattern_invalid = true;
      }
    }
    return filter;
  }

  std::vector<Filter>
  filters_from_config(const std::vector<config::Member>& members, const std::vector<std::string>& order) {
    std::vector<Filter> out;
    std::set<std::string> placed;
    for (const std::string& name : order) {
      const auto found = std::ranges::find(members, name, &config::Member::name);
      if (found != members.end() && placed.insert(name).second) {
        out.push_back(filter_from_member(*found));
      }
    }
    for (const config::Member& member : members) {
      if (!placed.contains(member.name)) {
        out.push_back(filter_from_member(member));
      }
    }
    return out;
  }

  // ---- Manager ---------------------------------------------------------------------------------------

  Manager::Manager(Clocks clocks) : clocks_(std::move(clocks)) {}

  const Notification* Manager::find(std::uint32_t id) const {
    const auto found = std::ranges::find(live_, id, &Notification::id);
    return found == live_.end() ? nullptr : &*found;
  }

  const HistoryEntry* Manager::find_history(std::uint32_t id) const {
    const auto found =
        std::ranges::find_if(history_, [id](const HistoryEntry& entry) { return entry.notification.id == id; });
    return found == history_.end() ? nullptr : &*found;
  }

  Manager::Dispatch Manager::dispatch_for(const Request& request) const {
    Dispatch dispatch;
    const Verdict verdict = resolve(
        filters_, FilterFields{request.app_name, request.category, request.desktop_entry, request.summary, request.body}
    );
    dispatch.allow_permanent = !verdict.matched || verdict.allow_permanent;
    if (verdict.matched && !verdict.allowed_urgencies.empty() && !verdict.allowed_urgencies.contains(request.urgency)) {
      dispatch.suppress = true;
      dispatch.show_toast = false;
      dispatch.save_history = false;
      return dispatch;
    }
    dispatch.show_toast = verdict.show_toast;
    // Internal notifications are toast-only (docs/parity/notifications.md, Model).
    dispatch.save_history = request.origin == Origin::External
        && verdict.save_history
        && request.urgency != Urgency::Low
        && !request.transient;
    dispatch.bypass_dnd = verdict.bypass_dnd;
    dispatch.suppress = !dispatch.show_toast && !dispatch.save_history;
    dispatch.override_duration_ms = verdict.override_duration_ms;
    return dispatch;
  }

  bool Manager::keeps_history(const Notification& notification) const {
    if (!history_tracks(notification)) {
      return false;
    }
    return resolve(
               filters_,
               FilterFields{
                   notification.app_name, notification.category, notification.desktop_entry, notification.summary,
                   notification.body
               }
    )
        .save_history;
  }

  std::uint32_t Manager::add(Request request) {
    if (request.actions.size() > kMaxActions * 2) {
      request.actions.resize(kMaxActions * 2);
    }
    const std::int64_t now = clocks_.steady_ms();
    const std::int64_t wall = clocks_.wall_ms();
    const Dispatch dispatch = dispatch_for(request);
    const DndPolicy policy = dispatch.bypass_dnd ? DndPolicy::Bypass : DndPolicy::Respect;

    std::int32_t timeout = request.timeout_ms;
    if (dispatch.override_duration_ms) {
      timeout = normalize_timeout(*dispatch.override_duration_ms);
    }
    if (timeout == 0 && !dispatch.allow_permanent) {
      timeout = kDefaultTimeoutMs;
    }
    const auto expiry = [now](std::int32_t ms) -> std::optional<std::int64_t> {
      return ms > 0 ? std::optional<std::int64_t>{now + ms} : std::nullopt;
    };

    if (request.replaces_id != 0) {
      if (suppressed_.contains(request.replaces_id)) {
        if (dispatch.suppress) {
          return request.replaces_id;
        }
        suppressed_.erase(request.replaces_id);
      }
      const auto found = std::ranges::find(live_, request.replaces_id, &Notification::id);
      if (found != live_.end()) {
        Notification& n = *found;
        const bool changed = n.app_name != request.app_name
            || n.summary != request.summary
            || n.body != request.body
            || (!request.sender.empty() && n.sender != request.sender)
            || n.timeout_ms != timeout
            || n.urgency != request.urgency
            || n.origin != request.origin
            || n.transient != request.transient
            || n.dnd != policy
            || n.actions != request.actions
            || n.icon != request.icon
            || n.icon_is_app_icon != request.icon_is_app_icon
            || n.image != request.image
            || n.category != request.category
            || n.desktop_entry != request.desktop_entry
            || n.glyph != request.glyph;
        n.origin = request.origin;
        n.transient = request.transient;
        n.app_name = std::move(request.app_name);
        n.dnd = policy;
        n.summary = std::move(request.summary);
        n.body = std::move(request.body);
        if (!request.sender.empty()) {
          n.sender = std::move(request.sender);
        }
        n.timeout_ms = timeout;
        n.urgency = request.urgency;
        n.actions = std::move(request.actions);
        n.icon = std::move(request.icon);
        n.icon_is_app_icon = request.icon_is_app_icon;
        n.image = std::move(request.image);
        n.category = std::move(request.category);
        n.desktop_entry = std::move(request.desktop_entry);
        n.glyph = std::move(request.glyph);
        n.suppress_sound = request.suppress_sound;
        n.received_ms = now;
        n.expiry_ms = expiry(timeout);
        n.received_wall_ms = wall;

        if (dispatch.save_history) {
          const bool unread_before = has_unread();
          upsert_history(n);
          history_changed(unread_before);
        } else {
          erase_history(n.id, std::nullopt);
        }
        if (changed && dispatch.show_toast) {
          signal_event_.emit(n, Event::Updated);
        }
        return n.id;
      }
    }

    if (dispatch.suppress) {
      const std::uint32_t id = next_id_++;
      suppressed_.insert(id);
      return id;
    }

    // An immediate burst of the same notification shows once.
    for (const Notification& existing : std::views::reverse(live_)) {
      if (existing.origin == request.origin
          && existing.app_name == request.app_name
          && existing.summary == request.summary
          && existing.body == request.body
          && existing.sender == request.sender
          && now - existing.received_ms < kDuplicateWindowMs) {
        return existing.id;
      }
    }

    Notification n;
    n.id = next_id_++;
    n.origin = request.origin;
    n.dnd = policy;
    n.transient = request.transient;
    n.app_name = std::move(request.app_name);
    n.summary = std::move(request.summary);
    n.body = std::move(request.body);
    n.sender = std::move(request.sender);
    n.timeout_ms = timeout;
    n.urgency = request.urgency;
    n.actions = std::move(request.actions);
    n.icon = std::move(request.icon);
    n.icon_is_app_icon = request.icon_is_app_icon;
    n.image = std::move(request.image);
    n.category = std::move(request.category);
    n.desktop_entry = std::move(request.desktop_entry);
    n.glyph = std::move(request.glyph);
    n.suppress_sound = request.suppress_sound;
    n.received_ms = now;
    n.expiry_ms = expiry(timeout);
    n.received_wall_ms = wall;
    live_.push_back(std::move(n));
    const Notification& added = live_.back();

    if (dispatch.save_history) {
      const bool unread_before = has_unread();
      upsert_history(added);
      history_changed(unread_before);
    }
    if (dispatch.show_toast) {
      signal_event_.emit(added, Event::Added);
    }
    return added.id;
  }

  void Manager::upsert_history(const Notification& notification) {
    bool seen = false;
    const auto found = std::ranges::find_if(history_, [&](const HistoryEntry& entry) {
      return entry.notification.id == notification.id;
    });
    if (found != history_.end()) {
      seen = found->seen;
      history_.erase(found);
    }
    history_.push_back(HistoryEntry{notification, true, seen || history_shown_, std::nullopt, ++serial_});
    while (history_.size() > kMaxHistory) {
      const HistoryEntry& oldest = history_.front();
      emit_pending_close(oldest.notification.id, oldest.close_reason.value_or(CloseReason::Expired));
      history_.pop_front();
    }
  }

  void Manager::mark_closed(std::uint32_t id, CloseReason reason) {
    const auto found =
        std::ranges::find_if(history_, [id](const HistoryEntry& entry) { return entry.notification.id == id; });
    if (found == history_.end()) {
      return;
    }
    found->active = false;
    // The sender withdrew it (read in the application), so it needs no attention.
    if (reason == CloseReason::ClosedByCall) {
      found->seen = true;
    }
    found->close_reason = reason;
    found->serial = ++serial_;
  }

  void Manager::erase_history(std::uint32_t id, std::optional<CloseReason> reason) {
    const auto found =
        std::ranges::find_if(history_, [id](const HistoryEntry& entry) { return entry.notification.id == id; });
    if (found == history_.end()) {
      return;
    }
    const bool unread_before = has_unread();
    emit_pending_close(id, reason.value_or(found->close_reason.value_or(CloseReason::Dismissed)));
    history_.erase(found);
    ++serial_;
    history_changed(unread_before);
  }

  void Manager::emit_pending_close(std::uint32_t id, CloseReason reason) {
    const auto found = pending_close_.find(id);
    if (found == pending_close_.end()) {
      return;
    }
    const std::string sender = std::move(found->second);
    pending_close_.erase(found);
    signal_closed_.emit(id, reason, sender);
  }

  bool Manager::close(std::uint32_t id, CloseReason reason) {
    if (suppressed_.erase(id) > 0) {
      return true;
    }

    const auto found = std::ranges::find(live_, id, &Notification::id);
    if (found == live_.end()) {
      if (!pending_close_.contains(id)) {
        return false;
      }
      emit_pending_close(id, reason);
      if (reason == CloseReason::Dismissed && !keep_dismissed_) {
        erase_history(id, std::nullopt);
      } else {
        const bool unread_before = has_unread();
        mark_closed(id, reason);
        history_changed(unread_before);
      }
      return true;
    }

    const Notification closed = *found;
    const bool unread_before = has_unread();
    if (keeps_history(closed)) {
      const bool in_history = find_history(id) != nullptr;
      if (reason == CloseReason::Dismissed && !keep_dismissed_) {
        if (in_history) {
          const auto entry =
              std::ranges::find_if(history_, [id](const HistoryEntry& e) { return e.notification.id == id; });
          history_.erase(entry);
          ++serial_;
        }
      } else if (in_history) {
        mark_closed(id, reason);
      }
    }
    live_.erase(found);
    signal_event_.emit(closed, Event::Closed);

    // An expired notification with actions keeps its close back, so its actions can still
    // be used from the history.
    if (reason == CloseReason::Expired && closed.has_invokable_actions() && find_history(id) != nullptr) {
      pending_close_.emplace(id, closed.sender);
    } else {
      signal_closed_.emit(id, reason, closed.sender);
    }
    history_changed(unread_before);
    return true;
  }

  const Notification* Manager::invokable(std::uint32_t id) const {
    if (const Notification* n = find(id)) {
      return n;
    }
    if (const HistoryEntry* entry = find_history(id); entry != nullptr && has_pending_close(id)) {
      return &entry->notification;
    }
    return nullptr;
  }

  void Manager::dismiss_after_invoke(std::uint32_t id) {
    if (find(id) != nullptr) {
      close(id, CloseReason::Dismissed);
      return;
    }
    const auto found =
        std::ranges::find_if(history_, [id](const HistoryEntry& entry) { return entry.notification.id == id; });
    if (found == history_.end()) {
      return;
    }
    const bool unread_before = has_unread();
    emit_pending_close(id, CloseReason::Dismissed);
    found->notification.actions.clear();
    found->active = false;
    found->serial = ++serial_;
    history_changed(unread_before);
  }

  bool Manager::invoke_action(std::uint32_t id, const std::string& key, bool close_after) {
    if (key.empty() || key == kInlineReplyAction) {
      return false;
    }
    const Notification* n = invokable(id);
    if (n == nullptr || !n->has_action(key)) {
      return false;
    }
    signal_action_.emit(id, key, n->sender, n->origin);
    if (close_after) {
      dismiss_after_invoke(id);
    }
    return true;
  }

  bool Manager::reply(std::uint32_t id, const std::string& text) {
    if (is_blank(text)) {
      return false;
    }
    const Notification* n = invokable(id);
    if (n == nullptr || !n->has_action(kInlineReplyAction)) {
      return false;
    }
    if (n->origin == Origin::External) {
      signal_reply_.emit(id, text, n->sender);
    }
    dismiss_after_invoke(id);
    return true;
  }

  void Manager::process_expired() {
    const std::int64_t now = clocks_.steady_ms();
    std::vector<std::uint32_t> due;
    for (const Notification& n : live_) {
      if (n.expiry_ms && now >= *n.expiry_ms) {
        due.push_back(n.id);
      }
    }
    for (const std::uint32_t id : due) {
      close(id, CloseReason::Expired);
    }
  }

  std::optional<std::int64_t> Manager::next_expiry_in_ms() const {
    const std::int64_t now = clocks_.steady_ms();
    std::optional<std::int64_t> next;
    for (const Notification& n : live_) {
      if (n.expiry_ms) {
        const std::int64_t in = std::max<std::int64_t>(0, *n.expiry_ms - now);
        next = next ? std::min(*next, in) : in;
      }
    }
    return next;
  }

  void Manager::pause_expiry(std::uint32_t id) {
    const auto found = std::ranges::find(live_, id, &Notification::id);
    if (found != live_.end()) {
      found->expiry_ms.reset();
    }
  }

  void Manager::resume_expiry(std::uint32_t id, std::optional<std::int64_t> remaining_ms) {
    const auto found = std::ranges::find(live_, id, &Notification::id);
    if (found == live_.end()) {
      return;
    }
    const std::int64_t now = clocks_.steady_ms();
    if (!remaining_ms) {
      found->expiry_ms = found->timeout_ms > 0 ? std::optional<std::int64_t>{now + found->timeout_ms} : std::nullopt;
      return;
    }
    found->expiry_ms = now + std::max<std::int64_t>(0, *remaining_ms);
  }

  void Manager::remove_history(std::uint32_t id) { erase_history(id, std::nullopt); }

  void Manager::clear_history() {
    if (history_.empty()) {
      return;
    }
    const bool unread_before = has_unread();
    for (const HistoryEntry& entry : history_) {
      emit_pending_close(entry.notification.id, entry.close_reason.value_or(CloseReason::Expired));
    }
    history_.clear();
    ++serial_;
    history_changed(unread_before);
  }

  void Manager::set_retention_hours(int hours) {
    retention_hours_ = std::max(0, hours);
    apply_retention();
  }

  void Manager::apply_retention() {
    if (retention_hours_ <= 0 || history_.empty()) {
      return;
    }
    const std::int64_t cutoff = clocks_.wall_ms() - static_cast<std::int64_t>(retention_hours_) * 3600 * 1000;
    const auto old = [cutoff](const HistoryEntry& entry) {
      return !entry.active && entry.notification.received_wall_ms > 0 && entry.notification.received_wall_ms <= cutoff;
    };
    if (std::ranges::none_of(history_, old)) {
      return;
    }
    const bool unread_before = has_unread();
    std::deque<HistoryEntry> kept;
    for (HistoryEntry& entry : history_) {
      if (old(entry)) {
        emit_pending_close(entry.notification.id, CloseReason::Expired);
      } else {
        kept.push_back(std::move(entry));
      }
    }
    history_ = std::move(kept);
    ++serial_;
    history_changed(unread_before);
  }

  void Manager::set_dnd(bool enabled) {
    if (dnd_ == enabled) {
      return;
    }
    dnd_ = enabled;
    signal_state_.emit();
  }

  bool Manager::has_unread() const {
    return std::ranges::any_of(history_, [](const HistoryEntry& entry) { return !entry.seen; });
  }

  int Manager::unread_count() const {
    return static_cast<int>(std::ranges::count_if(history_, [](const HistoryEntry& entry) { return !entry.seen; }));
  }

  void Manager::mark_all_seen() {
    if (!has_unread()) {
      return;
    }
    for (HistoryEntry& entry : history_) {
      entry.seen = true;
    }
    history_changed(true);
  }

  void Manager::history_changed(bool unread_before) {
    signal_history_changed_.emit();
    if (has_unread() != unread_before) {
      signal_state_.emit();
    }
  }

  void Manager::flush_pending_closes() {
    std::vector<std::uint32_t> ids;
    for (const auto& [id, sender] : pending_close_) {
      ids.push_back(id);
    }
    for (const std::uint32_t id : ids) {
      emit_pending_close(id, CloseReason::Expired);
    }
  }

  void Manager::load_history(std::deque<HistoryEntry> entries, std::uint32_t next_id, std::uint64_t serial) {
    std::erase_if(entries, [](const HistoryEntry& entry) { return !history_tracks(entry.notification); });
    const bool received_since_start = !live_.empty() || !history_.empty() || next_id_ > 1;
    next_id_ = std::max(next_id_, next_id);
    serial_ = std::max(serial_, serial);
    for (HistoryEntry& entry : entries) {
      // Nothing is live after a restart: no entry is active, and nothing can be invoked.
      entry.active = false;
      if (received_since_start) {
        entry.notification.id = next_id_++; // Clear of the ids handed out since start.
      } else {
        next_id_ = std::max(next_id_, entry.notification.id + 1);
      }
      entry.notification.expiry_ms.reset();
    }
    const bool unread_before = has_unread();
    for (HistoryEntry& entry : history_) {
      entry.serial = ++serial_;
      entries.push_back(std::move(entry));
    }
    while (entries.size() > kMaxHistory) {
      entries.pop_front();
    }
    history_ = std::move(entries);
    history_changed(unread_before);
    signal_state_.emit();
  }

  // ---- History file ------------------------------------------------------------------------------------

  std::string history_to_json(const HistoryFile& file) {
    using nlohmann::json;
    json root;
    root["version"] = 2;
    root["next_id"] = file.next_id;
    root["change_serial"] = file.serial;
    json entries = json::array();
    for (const HistoryEntry& entry : file.entries) {
      const Notification& n = entry.notification;
      json item;
      item["id"] = n.id;
      item["origin"] = n.origin == Origin::External ? "external" : "internal";
      item["app_name"] = n.app_name;
      item["summary"] = n.summary;
      item["body"] = n.body;
      item["timeout"] = n.timeout_ms;
      item["urgency"] = urgency_name(n.urgency);
      item["actions"] = n.actions;
      item["icon"] = n.icon.empty() ? json(nullptr) : json(n.icon);
      item["icon_is_app_icon"] = n.icon_is_app_icon;
      if (n.image && !n.image->file.empty()) {
        item["image_data"] = json{
            {"width", n.image->width},
            {"height", n.image->height},
            {"row_stride", n.image->row_stride},
            {"has_alpha", n.image->has_alpha},
            {"bits_per_sample", n.image->bits_per_sample},
            {"channels", n.image->channels},
            {"image_file", n.image->file},
        };
      } else {
        item["image_data"] = nullptr;
      }
      item["category"] = n.category.empty() ? json(nullptr) : json(n.category);
      item["desktop_entry"] = n.desktop_entry.empty() ? json(nullptr) : json(n.desktop_entry);
      item["received_wall_ms"] = n.received_wall_ms;

      json wrapper;
      wrapper["notification"] = std::move(item);
      wrapper["active"] = entry.active;
      wrapper["seen"] = entry.seen;
      wrapper["close_reason"] = entry.close_reason ? json(reason_name(*entry.close_reason)) : json(nullptr);
      wrapper["event_serial"] = entry.serial;
      entries.push_back(std::move(wrapper));
    }
    root["entries"] = std::move(entries);
    return root.dump(2, ' ', false, json::error_handler_t::replace);
  }

  std::optional<HistoryFile> history_from_json(std::string_view text) {
    using nlohmann::json;
    const json root = json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
      return std::nullopt;
    }
    const auto version = root.value("version", 2);
    if (version != 1 && version != 2) {
      return std::nullopt;
    }
    const auto entries = root.find("entries");
    if (entries == root.end() || !entries->is_array()) {
      return std::nullopt;
    }

    HistoryFile file;
    try {
      file.next_id = root.value("next_id", 1U);
      file.serial = root.value("change_serial", std::uint64_t{0});
      std::uint32_t max_id = 0;
      std::uint64_t max_serial = 0;
      for (const json& wrapper : *entries) {
        if (!wrapper.is_object() || !wrapper.contains("notification") || !wrapper["notification"].is_object()) {
          return std::nullopt;
        }
        const json& item = wrapper["notification"];
        HistoryEntry entry;
        Notification& n = entry.notification;
        n.id = item.value("id", 0U);
        n.origin = item.value("origin", std::string{"external"}) == "internal" ? Origin::Internal : Origin::External;
        n.app_name = item.value("app_name", std::string{});
        n.summary = item.value("summary", std::string{});
        n.body = item.value("body", std::string{});
        n.timeout_ms = item.value("timeout", 0);
        n.urgency = urgency_from_name(item.value("urgency", std::string{"normal"}));
        if (const auto actions = item.find("actions"); actions != item.end() && actions->is_array()) {
          for (const json& action : *actions) {
            if (action.is_string()) {
              n.actions.push_back(action.get<std::string>());
            }
          }
        }
        if (n.actions.size() % 2 != 0) {
          n.actions.pop_back();
        }
        if (const auto icon = item.find("icon"); icon != item.end() && icon->is_string()) {
          n.icon = icon->get<std::string>();
        }
        n.icon_is_app_icon = item.value("icon_is_app_icon", false);
        if (const auto image = item.find("image_data"); image != item.end() && image->is_object()) {
          Image picture;
          picture.width = image->value("width", 0);
          picture.height = image->value("height", 0);
          picture.row_stride = image->value("row_stride", 0);
          picture.has_alpha = image->value("has_alpha", true);
          picture.bits_per_sample = image->value("bits_per_sample", 8);
          picture.channels = image->value("channels", 4);
          picture.file = image->value("image_file", std::string{});
          if (!picture.file.empty()) {
            n.image = std::move(picture);
          }
        }
        if (const auto category = item.find("category"); category != item.end() && category->is_string()) {
          n.category = category->get<std::string>();
        }
        if (const auto desktop = item.find("desktop_entry"); desktop != item.end() && desktop->is_string()) {
          n.desktop_entry = desktop->get<std::string>();
        }
        n.received_wall_ms = item.value("received_wall_ms", std::int64_t{0});
        entry.active = wrapper.value("active", false);
        entry.seen = wrapper.value("seen", true);
        if (const auto reason = wrapper.find("close_reason"); reason != wrapper.end() && reason->is_string()) {
          entry.close_reason = reason_from_name(reason->get<std::string>());
        }
        entry.serial = wrapper.value("event_serial", std::uint64_t{0});
        max_id = std::max(max_id, n.id);
        max_serial = std::max(max_serial, entry.serial);
        file.entries.push_back(std::move(entry));
      }
      file.next_id = std::max(file.next_id, max_id + 1);
      file.serial = std::max(file.serial, max_serial);
    } catch (const json::exception&) {
      return std::nullopt;
    }
    while (file.entries.size() > kMaxHistory) {
      file.entries.pop_front();
    }
    return file;
  }

} // namespace shelly::notifications
