// shelly-config-doc: writes docs/CONFIG.md from the config schema (CFG-02).
//
//   shelly-config-doc                 print the reference
//   shelly-config-doc --write FILE    write it to FILE
//   shelly-config-doc --check FILE    exit 1 when FILE is out of date
//
// Dev-only, not installed. `meson compile -C build config-doc` runs --write, and
// `meson test` runs --check so the committed file cannot drift from the schema.

#include "core/config/docgen.hpp"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

int main(int argc, char** argv) {
  const std::string reference = shelly::config::generate_reference();

  if (argc == 1) {
    std::cout << reference;
    return 0;
  }

  const std::string_view mode = argv[1];
  if (argc != 3 || (mode != "--write" && mode != "--check")) {
    std::cerr << "usage: shelly-config-doc [--write FILE | --check FILE]\n";
    return 2;
  }
  const char* path = argv[2];

  if (mode == "--write") {
    std::ofstream out{path, std::ios::binary | std::ios::trunc};
    out << reference;
    if (!out) {
      std::cerr << "shelly-config-doc: cannot write " << path << "\n";
      return 1;
    }
    return 0;
  }

  std::ifstream in{path, std::ios::binary};
  if (!in) {
    std::cerr << "shelly-config-doc: " << path << " is missing. Run: meson compile -C build config-doc\n";
    return 1;
  }
  std::ostringstream current;
  current << in.rdbuf();
  // Git may check the file out with CRLF line endings on Windows.
  std::string normalized;
  for (const char c : current.str()) {
    if (c != '\r') {
      normalized.push_back(c);
    }
  }
  if (normalized != reference) {
    std::cerr
        << "shelly-config-doc: "
        << path
        << " does not match the config schema. Run: meson compile -C build config-doc\n";
    return 1;
  }
  return 0;
}
