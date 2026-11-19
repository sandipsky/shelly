// shelly-pam-helper: runs the PAM conversation for the lock screen (ARCH-04, LOCK-06).
//
// A separate, minimal executable, started by the shell for each attempt, so that PAM
// modules are never loaded into the shell, a hung module can be killed, and a
// distribution whose PAM stack needs extra privileges for an unprivileged password check
// can grant them to this program alone. It takes no arguments, authenticates only the
// user who runs it, and links neither GTK nor libshelly-core.
//
// Ported from Noctalia v5.5.0, src/auth/pam_helper_main.cpp, with the PAM service fixed
// to "shelly" and the failure's text sent back (docs/parity/lockscreen.md, point 5).
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.

#include "pam_helper/protocol.hpp"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <pwd.h>
#include <security/pam_appl.h>
#include <string>
#include <unistd.h>
#include <vector>

#ifndef SHELLY_PAM_SERVICE
#error "SHELLY_PAM_SERVICE must be defined"
#endif

namespace {

  namespace protocol = shelly::pam_helper;

  struct Conversation {
    const char* password = nullptr;
    bool password_sent = false;
  };

  struct Handle {
    pam_handle_t* pam = nullptr;
    int last = PAM_SUCCESS;

    Handle() = default;
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() {
      if (pam != nullptr) {
        pam_end(pam, last);
      }
    }
  };

  void free_replies(pam_response* replies, int count) {
    for (int i = 0; i < count; ++i) {
      if (replies[i].resp != nullptr) {
        protocol::wipe(replies[i].resp, std::strlen(replies[i].resp));
        std::free(replies[i].resp);
      }
    }
    std::free(replies);
  }

  int converse(int count, const pam_message** messages, pam_response** response, void* data) {
    if (count <= 0 || messages == nullptr || response == nullptr || data == nullptr) {
      return PAM_CONV_ERR;
    }
    auto* conversation = static_cast<Conversation*>(data);
    auto* replies = static_cast<pam_response*>(std::calloc(static_cast<std::size_t>(count), sizeof(pam_response)));
    if (replies == nullptr) {
      return PAM_BUF_ERR;
    }
    for (int i = 0; i < count; ++i) {
      if (messages[i] == nullptr) {
        free_replies(replies, i);
        return PAM_CONV_ERR;
      }
      switch (messages[i]->msg_style) {
      case PAM_PROMPT_ECHO_OFF:
        // The password goes out once: a module that asks again after a failure must not
        // get it again, or the stack loops for ever.
        if (conversation->password_sent) {
          free_replies(replies, i);
          return PAM_CONV_ERR;
        }
        replies[i].resp = ::strdup(conversation->password != nullptr ? conversation->password : "");
        conversation->password_sent = true;
        break;
      case PAM_PROMPT_ECHO_ON:
        replies[i].resp = ::strdup("");
        break;
      case PAM_ERROR_MSG:
      case PAM_TEXT_INFO:
        replies[i].resp = nullptr;
        break;
      default:
        free_replies(replies, i + 1);
        return PAM_CONV_ERR;
      }
      if ((messages[i]->msg_style == PAM_PROMPT_ECHO_OFF || messages[i]->msg_style == PAM_PROMPT_ECHO_ON)
          && replies[i].resp == nullptr) {
        free_replies(replies, i + 1);
        return PAM_BUF_ERR;
      }
    }
    *response = replies;
    return PAM_SUCCESS;
  }

  std::string current_user() {
    passwd entry{};
    passwd* result = nullptr;
    std::vector<char> buffer(4096);
    while (true) {
      const int rc = getpwuid_r(getuid(), &entry, buffer.data(), buffer.size(), &result);
      if (rc == 0 && result != nullptr) {
        return result->pw_name != nullptr ? result->pw_name : "";
      }
      if (rc != ERANGE || buffer.size() > (1U << 20)) {
        return {};
      }
      buffer.resize(buffer.size() * 2);
    }
  }

  struct Outcome {
    protocol::Status status = protocol::Status::Failed;
    int code = PAM_SUCCESS;
    std::string message;
  };

  Outcome authenticate(const std::string& password) {
    const std::string user = current_user();
    if (user.empty()) {
      return {protocol::Status::UserUnavailable, PAM_USER_UNKNOWN, {}};
    }

    Conversation conversation{.password = password.c_str()};
    const pam_conv conv{.conv = &converse, .appdata_ptr = &conversation};
    Handle handle;
    const int started = pam_start(SHELLY_PAM_SERVICE, user.c_str(), &conv, &handle.pam);
    if (started != PAM_SUCCESS || handle.pam == nullptr) {
      return {protocol::Status::StartFailed, started, {}};
    }

    int rc = pam_authenticate(handle.pam, 0);
    if (rc == PAM_SUCCESS) {
      // An unprivileged locker cannot read the shadow database for the account stack:
      // pam_unix says PAM_AUTHINFO_UNAVAIL, pam_tcb PAM_CRED_INSUFFICIENT. Authentication
      // has already proved who it is.
      const int account = pam_acct_mgmt(handle.pam, 0);
      if (account != PAM_SUCCESS && account != PAM_AUTHINFO_UNAVAIL && account != PAM_CRED_INSUFFICIENT) {
        rc = account;
      }
    }
    handle.last = rc;
    if (rc == PAM_SUCCESS) {
      // A failing credential provider must not refuse an otherwise valid unlock.
      handle.last = pam_setcred(handle.pam, PAM_REFRESH_CRED);
      return {protocol::Status::Success, rc, {}};
    }
    const char* text = pam_strerror(handle.pam, rc);
    return {protocol::Status::Failed, rc, text != nullptr ? text : ""};
  }

  bool reply(const Outcome& outcome) {
    const auto status = static_cast<std::uint8_t>(outcome.status);
    const auto code = static_cast<std::int32_t>(outcome.code);
    const std::string message = outcome.message.substr(0, protocol::kMaxMessageBytes);
    const auto length = static_cast<std::uint16_t>(message.size());
    return protocol::write_all(STDOUT_FILENO, &protocol::kProtocolVersion, sizeof(protocol::kProtocolVersion))
        && protocol::write_all(STDOUT_FILENO, &status, sizeof(status))
        && protocol::write_all(STDOUT_FILENO, &code, sizeof(code))
        && protocol::write_all(STDOUT_FILENO, &length, sizeof(length))
        && (length == 0 || protocol::write_all(STDOUT_FILENO, message.data(), length));
  }

} // namespace

int main(int argc, char** /*argv*/) {
  if (argc != 1) {
    return protocol::kExitProtocolError;
  }

  std::uint8_t version = 0;
  if (!protocol::read_all(STDIN_FILENO, &version, sizeof(version))) {
    return protocol::kExitProtocolError;
  }
  if (version != protocol::kProtocolVersion) {
    (void)protocol::write_all(STDOUT_FILENO, &protocol::kProtocolVersion, sizeof(protocol::kProtocolVersion));
    return protocol::kExitProtocolError;
  }
  std::uint32_t length = 0;
  if (!protocol::read_all(STDIN_FILENO, &length, sizeof(length)) || length > protocol::kMaxPasswordBytes) {
    return protocol::kExitProtocolError;
  }
  std::string password(length, '\0');
  if (length > 0 && !protocol::read_all(STDIN_FILENO, password.data(), length)) {
    protocol::wipe(password);
    return protocol::kExitProtocolError;
  }

  const Outcome outcome = authenticate(password);
  protocol::wipe(password);

  if (!reply(outcome)) {
    return protocol::kExitProtocolError;
  }
  return outcome.status == protocol::Status::Success ? protocol::kExitSuccess : protocol::kExitFailure;
}
