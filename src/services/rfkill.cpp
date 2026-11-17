// Ported from the reference's src/system/rfkill_helper.cpp and the rfkill step of
// src/dbus/network/network_manager_service.cpp.
// Copyright (c) 2026 noctalia-dev, MIT licence (THIRD_PARTY_NOTICES.md).

#include "services/rfkill.hpp"

#include "core/log.hpp"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <linux/rfkill.h>
#include <string>
#include <unistd.h>

namespace shelly::services::rfkill {

  namespace {

    constexpr log::Domain kLog{"rfkill"};

  } // namespace

  void unblock(std::string_view type) {
    namespace fs = std::filesystem;
    std::error_code error;
    bool blocked = false;
    for (const fs::directory_entry& entry : fs::directory_iterator("/sys/class/rfkill", error)) {
      std::string kind;
      std::ifstream(entry.path() / "type") >> kind;
      if (kind != type) {
        continue;
      }
      int soft = 0;
      int hard = 0;
      std::ifstream(entry.path() / "soft") >> soft;
      std::ifstream(entry.path() / "hard") >> hard;
      if (hard != 0) {
        kLog.warning_once(std::string{type} + "-hard", std::string{type} + " is blocked by a hardware switch");
      }
      blocked = blocked || soft != 0;
    }
    if (!blocked) {
      return;
    }
    const int fd = ::open("/dev/rfkill", O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
      kLog.warning_once(std::string{type} + "-open", std::string{"cannot open /dev/rfkill: "} + std::strerror(errno));
      return;
    }
    // One event for every switch of the type, including ones that appear later.
    rfkill_event event{};
    event.type = type == "bluetooth" ? RFKILL_TYPE_BLUETOOTH : RFKILL_TYPE_WLAN;
    event.op = RFKILL_OP_CHANGE_ALL;
    if (::write(fd, &event, sizeof(event)) < 0) {
      kLog.warning_once(
          std::string{type} + "-write", std::string{"cannot unblock "} + std::string{type} + ": " + std::strerror(errno)
      );
    }
    ::close(fd);
  }

} // namespace shelly::services::rfkill
