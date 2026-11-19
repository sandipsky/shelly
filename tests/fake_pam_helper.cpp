// A stand-in for shelly-pam-helper in the unit tests (LOCK-06, LOCK-21): it speaks the
// real wire protocol, but its answer comes from SHELLY_FAKE_PAM_MODE instead of PAM.
//
//   check    success for the password "right", "Authentication failure" otherwise
//   crash    reads the request, then aborts
//   hang     reads the request, then sleeps (the shell must kill it)
//   garbage  answers with another protocol version
//   liar     claims success but exits with status 1
//   silent   exits 0 without answering
#include "pam_helper/protocol.hpp"

#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>

namespace protocol = shelly::pam_helper;

namespace {

  bool answer(protocol::Status status, std::int32_t code, const std::string& message) {
    const auto raw = static_cast<std::uint8_t>(status);
    const auto length = static_cast<std::uint16_t>(message.size());
    return protocol::write_all(STDOUT_FILENO, &protocol::kProtocolVersion, 1)
        && protocol::write_all(STDOUT_FILENO, &raw, 1)
        && protocol::write_all(STDOUT_FILENO, &code, sizeof(code))
        && protocol::write_all(STDOUT_FILENO, &length, sizeof(length))
        && (length == 0 || protocol::write_all(STDOUT_FILENO, message.data(), length));
  }

} // namespace

int main() {
  const char* mode_env = std::getenv("SHELLY_FAKE_PAM_MODE");
  const std::string mode = mode_env != nullptr ? mode_env : "check";
  if (mode == "silent") {
    return 0;
  }
  if (mode == "garbage") {
    const std::uint8_t other = 9;
    (void)protocol::write_all(STDOUT_FILENO, &other, 1);
    return protocol::kExitProtocolError;
  }
  std::uint8_t version = 0;
  std::uint32_t length = 0;
  if (!protocol::read_all(STDIN_FILENO, &version, 1)
      || version != protocol::kProtocolVersion
      || !protocol::read_all(STDIN_FILENO, &length, sizeof(length))
      || length > protocol::kMaxPasswordBytes) {
    return protocol::kExitProtocolError;
  }
  std::string password(length, '\0');
  if (length > 0 && !protocol::read_all(STDIN_FILENO, password.data(), length)) {
    return protocol::kExitProtocolError;
  }
  if (mode == "crash") {
    std::abort();
  }
  if (mode == "hang") {
    ::sleep(60);
    return protocol::kExitFailure;
  }
  if (mode == "liar") {
    (void)answer(protocol::Status::Success, 0, {});
    return protocol::kExitFailure;
  }
  const bool right = password == "right";
  if (!answer(
          right ? protocol::Status::Success : protocol::Status::Failed, right ? 0 : 7,
          right ? std::string{} : std::string{"Authentication failure"}
      )) {
    return protocol::kExitProtocolError;
  }
  return right ? protocol::kExitSuccess : protocol::kExitFailure;
}
