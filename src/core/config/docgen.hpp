#pragma once

#include <string>

namespace shelly::config {

  // docs/CONFIG.md, generated from the schema (CFG-02). Markdown.
  [[nodiscard]] std::string generate_reference();

  // A complete config.toml with every setting at its default.
  [[nodiscard]] std::string generate_default_config();

} // namespace shelly::config
