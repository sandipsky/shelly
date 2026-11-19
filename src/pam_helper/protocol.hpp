#pragma once

// The wire format between the shell and shelly-pam-helper (ARCH-04, LOCK-06;
// docs/parity/lockscreen.md, point 5).
//
//   shell -> helper (standard input):   u8 version, u32 length, password bytes
//   helper -> shell (standard output):  u8 version, u8 status, i32 PAM return code,
//                                       u16 length, message bytes (pam_strerror's text)
//
// Integers are in the machine's byte order: both ends run on the same machine. Both
// sides lead with the version, so a running shell and a helper from a newer package fail
// cleanly instead of misreading each other; on a version mismatch the helper answers with
// its version alone. The helper exits 0 on success, 1 on a reported failure and 2 on a
// protocol error.
//
// Follows Noctalia v5.5.0's src/auth/pam_helper_protocol.h, with the message text added
// so that the shell never links libpam. Copyright (c) 2026 noctalia-dev. MIT licence; see
// THIRD_PARTY_NOTICES.md.
//
// Header-only and free of Shelly's libraries: the helper links neither GTK nor
// libshelly-core (ARCH-04).

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <unistd.h>

namespace shelly::pam_helper {

  inline constexpr std::uint8_t kProtocolVersion = 1;
  inline constexpr std::size_t kMaxPasswordBytes = 64 * 1024;
  inline constexpr std::size_t kMaxMessageBytes = 512;

  enum class Status : std::uint8_t {
    Success = 0,
    Failed = 1,
    UserUnavailable = 2,
    StartFailed = 3,
  };
  inline constexpr Status kLastStatus = Status::StartFailed;

  inline constexpr int kExitSuccess = 0;
  inline constexpr int kExitFailure = 1;
  inline constexpr int kExitProtocolError = 2;

  // The fixed part of a reply: version, status, PAM code, message length.
  inline constexpr std::size_t kReplyHeaderBytes = 1 + 1 + 4 + 2;

  struct Reply {
    std::uint8_t version = 0;
    Status status = Status::Failed;
    std::int32_t pam_code = 0;
    std::string message;
  };

  // Reads a reply out of `bytes`. Nothing while it is incomplete or malformed; `complete`
  // says which: true once the bytes hold a whole reply or can never become one (a wrong
  // version, an unknown status, an over-long message).
  [[nodiscard]] inline std::optional<Reply> parse_reply(const std::uint8_t* bytes, std::size_t size, bool& complete) {
    complete = false;
    if (size < 1) {
      return std::nullopt;
    }
    Reply reply;
    reply.version = bytes[0];
    if (reply.version != kProtocolVersion) {
      complete = true;
      return std::nullopt;
    }
    if (size < kReplyHeaderBytes) {
      return std::nullopt;
    }
    if (bytes[1] > static_cast<std::uint8_t>(kLastStatus)) {
      complete = true;
      return std::nullopt;
    }
    reply.status = static_cast<Status>(bytes[1]);
    std::memcpy(&reply.pam_code, bytes + 2, sizeof(reply.pam_code));
    std::uint16_t length = 0;
    std::memcpy(&length, bytes + 6, sizeof(length));
    if (length > kMaxMessageBytes) {
      complete = true;
      return std::nullopt;
    }
    if (size < kReplyHeaderBytes + length) {
      return std::nullopt;
    }
    reply.message.assign(reinterpret_cast<const char*>(bytes + kReplyHeaderBytes), length);
    complete = true;
    return reply;
  }

  // Blocking helpers for the helper's own standard streams.
  [[nodiscard]] inline bool write_all(int fd, const void* data, std::size_t length) {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    while (length > 0) {
      const ssize_t written = ::write(fd, bytes, length);
      if (written > 0) {
        bytes += written;
        length -= static_cast<std::size_t>(written);
      } else if (written < 0 && errno == EINTR) {
        continue;
      } else {
        return false;
      }
    }
    return true;
  }

  [[nodiscard]] inline bool read_all(int fd, void* data, std::size_t length) {
    auto* bytes = static_cast<std::uint8_t*>(data);
    while (length > 0) {
      const ssize_t got = ::read(fd, bytes, length);
      if (got > 0) {
        bytes += got;
        length -= static_cast<std::size_t>(got);
      } else if (got < 0 && errno == EINTR) {
        continue;
      } else {
        return false;
      }
    }
    return true;
  }

  // Overwrites a secret before it is freed, in a way the compiler may not drop.
  inline void wipe(void* data, std::size_t length) {
    volatile auto* bytes = static_cast<volatile std::uint8_t*>(data);
    for (std::size_t i = 0; i < length; ++i) {
      bytes[i] = 0;
    }
  }

  inline void wipe(std::string& text) {
    if (!text.empty()) {
      wipe(text.data(), text.size());
    }
    text.clear();
  }

} // namespace shelly::pam_helper
