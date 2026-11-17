#pragma once

#include "core/config/schema.hpp"

#include <string_view>
#include <vector>

// The Settings search (SET-20 to SET-25). The index is the schema itself (CFG-02), so
// every setting is searchable by construction (SET-21).
namespace shelly::config {

  // The settings that match `query`, best match first.
  //
  // Matching (SET-21) is case-insensitive and tolerates partial words: the query is
  // split at white space, and every part has to occur somewhere in the setting's label,
  // description, keywords, group, page or sub-page name. A part that starts a word
  // counts for more than one found inside a word, and a hit in the label for more
  // than one in the description. Equal matches keep the order of `candidates`.
  //
  // An empty or blank query matches nothing. Search covers Shelly's settings only
  // (SET-25): `candidates` is normally the built settings of the schema.
  [[nodiscard]] std::vector<const Setting*>
  search_settings(std::string_view query, const std::vector<const Setting*>& candidates);

  // The settings Settings shows, in schema order: every one whose feature is built.
  [[nodiscard]] std::vector<const Setting*> searchable_settings();

} // namespace shelly::config
