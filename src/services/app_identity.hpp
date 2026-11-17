#pragma once

#include <string>
#include <string_view>
#include <vector>

// From a window's app id to the application it belongs to (AW-04,
// docs/parity/active-window.md, "Icon resolution" and "Application name").
//
// Ported from Noctalia v5.5.0: src/system/app_identity.cpp and the icon lookup of
// src/shell/bar/widgets/active_window_widget.cpp.
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.
namespace shelly::services {

  // What is needed of one desktop entry.
  struct AppEntry {
    std::string id;               // The desktop file's name without ".desktop".
    std::string name;             // Name=, localised.
    std::string icon;             // Icon=: a themed icon name, or an absolute path.
    std::string startup_wm_class; // StartupWMClass=
    std::string exec;             // Exec=

    bool operator==(const AppEntry&) const = default;
  };

  // The entry an app id belongs to, or nullptr. Applications are careless about what
  // they call themselves, so this tries, in order: an exact match on the desktop id or
  // StartupWMClass (also ignoring case and punctuation) or on the name; the last
  // component of a reverse-domain id; shared words; and Steam's own scheme. At every
  // stage two entries that match equally well are both rejected: a wrong icon is worse
  // than none.
  [[nodiscard]] const AppEntry* find_entry(const std::vector<AppEntry>& entries, std::string_view app_id);

  // The icon names worth trying for an app id, best first: the entry's icon, icons
  // reached through looser keys, and last the app id itself. The caller takes the
  // first one its icon theme has.
  [[nodiscard]] std::vector<std::string> icon_candidates(const std::vector<AppEntry>& entries, std::string_view app_id);

  // What to call the application: its entry's name, or the app id when it has none.
  [[nodiscard]] std::string application_name(const std::vector<AppEntry>& entries, std::string_view app_id);

} // namespace shelly::services
