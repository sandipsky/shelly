#pragma once

#include <string_view>

// rfkill: radios a login screen or a key left switched off (docs/parity/network.md and
// bluetooth.md, power on). Blocking file I/O: call from a worker thread (NFR-01).
namespace shelly::services::rfkill {

  // Clears the soft block of every switch of `type` ("wlan", "bluetooth") through
  // /dev/rfkill, when one is set. A hard block, or no write access, is logged once and
  // otherwise ignored: the caller asks its daemon to power on anyway.
  void unblock(std::string_view type);

} // namespace shelly::services::rfkill
