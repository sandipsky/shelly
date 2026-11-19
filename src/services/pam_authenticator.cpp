// The way the result is judged follows Noctalia v5.5.0's src/auth/pam_authenticator.cpp.
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.

#include "services/pam_authenticator.hpp"

#include "core/log.hpp"
#include "pam_helper/protocol.hpp"
#include "shelly_build_config.hpp"

#include <array>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <glib-unix.h>
#include <glib.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <system_error>
#include <unistd.h>
#include <vector>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"auth"};

    constexpr const char* kHelperName = "shelly-pam-helper";

    // The reference's texts (en.json, auth.pam.*), and one for the time limit.
    constexpr const char* kStartFailed = "PAM start failed";
    constexpr const char* kUserUnavailable = "Unable to resolve current user";
    constexpr const char* kFailed = "Authentication failed";
    constexpr const char* kTimedOut = "Authentication timed out";

    bool executable(const std::filesystem::path& path) { return ::access(path.c_str(), X_OK) == 0; }

    void close_fd(int& fd) {
      if (fd >= 0) {
        ::close(fd);
        fd = -1;
      }
    }

    void reap_quietly(GPid pid) {
      g_child_watch_add(pid, [](GPid child, gint, gpointer) { g_spawn_close_pid(child); }, nullptr);
    }

  } // namespace

  struct PamAuthenticator::Attempt {
    PamAuthenticator* owner = nullptr;
    GPid pid = 0;
    int fd = -1; // Our end of the socket pair.
    guint io_source = 0;
    guint child_source = 0;
    guint timeout_source = 0;
    std::vector<std::uint8_t> received;
    bool input_done = false; // The reply is complete, or the helper closed its end.
    bool exited = false;
    int wait_status = 0;
    bool timed_out = false;
    Done done;

    void remove_sources() {
      for (guint* source : {&io_source, &timeout_source, &child_source}) {
        if (*source != 0) {
          g_source_remove(*source);
          *source = 0;
        }
      }
    }
  };

  PamAuthenticator::PamAuthenticator(std::filesystem::path helper, std::chrono::milliseconds timeout)
      : helper_(std::move(helper)), timeout_(timeout) {}

  PamAuthenticator::~PamAuthenticator() { cancel(); }

  std::filesystem::path PamAuthenticator::find_helper() {
    std::error_code error;
    const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", error);
    if (!error) {
      const std::filesystem::path sibling = self.parent_path() / kHelperName;
      if (executable(sibling)) {
        return sibling;
      }
    }
    return SHELLY_PAM_HELPER_PATH;
  }

  bool PamAuthenticator::start(std::string_view password, Done done) {
    if (attempt_) {
      return false;
    }
    auto attempt = std::make_shared<Attempt>();
    attempt->owner = this;
    attempt->done = std::move(done);
    attempt_ = attempt;

    const auto fail_soon = [this](const char* why) {
      kLog.warning("cannot run {}: {}", helper_.string(), why);
      // Reported from the main loop, never from inside start().
      attempt_->timeout_source = g_idle_add(
          [](gpointer data) {
            auto* self = static_cast<Attempt*>(data);
            self->timeout_source = 0;
            self->owner->finish(Result{false, kStartFailed});
            return G_SOURCE_REMOVE;
          },
          attempt_.get()
      );
      return true;
    };

    if (password.size() > pam_helper::kMaxPasswordBytes) {
      return fail_soon("the password is too long");
    }
    if (!executable(helper_)) {
      return fail_soon("not found or not executable");
    }

    int pair[2] = {-1, -1};
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) != 0) {
      return fail_soon(std::strerror(errno));
    }
    // One socket is both the helper's standard input and its standard output.
    const std::string program = helper_.string();
    std::array<char*, 2> argv = {const_cast<char*>(program.c_str()), nullptr};
    GError* error = nullptr;
    const gboolean spawned = g_spawn_async_with_pipes_and_fds(
        nullptr, argv.data(), nullptr, G_SPAWN_DO_NOT_REAP_CHILD, nullptr, nullptr, pair[1], pair[1], -1, nullptr,
        nullptr, 0, &attempt->pid, nullptr, nullptr, nullptr, &error
    );
    ::close(pair[1]);
    if (spawned == FALSE) {
      ::close(pair[0]);
      const std::string why = error != nullptr ? error->message : "unknown error";
      g_clear_error(&error);
      return fail_soon(why.c_str());
    }
    attempt->fd = pair[0];
    ::fcntl(attempt->fd, F_SETFL, ::fcntl(attempt->fd, F_GETFL) | O_NONBLOCK);

    // The request, written at once and wiped (LOCK-23). A fresh socket's buffer takes it
    // whole; MSG_NOSIGNAL keeps a helper that died early from raising SIGPIPE.
    const auto length = static_cast<std::uint32_t>(password.size());
    std::vector<std::uint8_t> request(1 + sizeof(length) + password.size());
    request[0] = pam_helper::kProtocolVersion;
    std::memcpy(request.data() + 1, &length, sizeof(length));
    if (!password.empty()) {
      std::memcpy(request.data() + 1 + sizeof(length), password.data(), password.size());
    }
    std::size_t sent = 0;
    while (sent < request.size()) {
      const ssize_t written = ::send(attempt->fd, request.data() + sent, request.size() - sent, MSG_NOSIGNAL);
      if (written > 0) {
        sent += static_cast<std::size_t>(written);
      } else if (written < 0 && errno == EINTR) {
        continue;
      } else {
        break;
      }
    }
    pam_helper::wipe(request.data(), request.size());
    if (sent < request.size()) {
      // A helper that rejects our version answers with its own before it closes; read on.
      kLog.debug("the helper did not take the whole request");
    }

    attempt->io_source = g_unix_fd_add(
        attempt->fd, static_cast<GIOCondition>(G_IO_IN | G_IO_HUP | G_IO_ERR),
        [](gint fd, GIOCondition, gpointer data) -> gboolean {
          auto* self = static_cast<Attempt*>(data);
          std::array<std::uint8_t, 256> buffer{};
          while (true) {
            const ssize_t got = ::read(fd, buffer.data(), buffer.size());
            if (got > 0) {
              self->received.insert(self->received.end(), buffer.begin(), buffer.begin() + got);
              bool complete = false;
              (void)pam_helper::parse_reply(self->received.data(), self->received.size(), complete);
              if (complete || self->received.size() > pam_helper::kReplyHeaderBytes + pam_helper::kMaxMessageBytes) {
                self->input_done = true;
                break;
              }
              continue;
            }
            if (got < 0 && errno == EINTR) {
              continue;
            }
            if (got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
              return G_SOURCE_CONTINUE;
            }
            self->input_done = true; // End of file, or an error.
            break;
          }
          self->io_source = 0;
          if (self->exited) {
            self->owner->finish({});
          }
          return G_SOURCE_REMOVE;
        },
        attempt.get()
    );
    attempt->child_source = g_child_watch_add(
        attempt->pid,
        [](GPid pid, gint status, gpointer data) {
          auto* self = static_cast<Attempt*>(data);
          g_spawn_close_pid(pid);
          self->child_source = 0;
          self->exited = true;
          self->wait_status = status;
          if (self->input_done) {
            self->owner->finish({});
          }
        },
        attempt.get()
    );
    attempt->timeout_source = g_timeout_add(
        static_cast<guint>(timeout_.count()),
        [](gpointer data) {
          auto* self = static_cast<Attempt*>(data);
          self->timeout_source = 0;
          self->timed_out = true;
          kLog.warning("the PAM helper did not answer in time; stopping it");
          self->owner->finish(Result{false, kTimedOut});
          return G_SOURCE_REMOVE;
        },
        attempt.get()
    );
    return true;
  }

  void PamAuthenticator::cancel() {
    if (!attempt_) {
      return;
    }
    std::shared_ptr<Attempt> attempt = std::move(attempt_);
    attempt->remove_sources();
    close_fd(attempt->fd);
    if (attempt->pid != 0 && !attempt->exited) {
      ::kill(attempt->pid, SIGKILL);
      reap_quietly(attempt->pid);
    }
  }

  // Judges the attempt once the helper has exited and its answer is in, or right away
  // for a result decided here (`decided` holds a message then).
  void PamAuthenticator::finish(Result decided) {
    if (!attempt_) {
      return;
    }
    std::shared_ptr<Attempt> attempt = std::move(attempt_);
    attempt->remove_sources();
    close_fd(attempt->fd);
    if (attempt->pid != 0 && !attempt->exited) {
      ::kill(attempt->pid, SIGKILL);
      reap_quietly(attempt->pid);
    }

    Result result = std::move(decided);
    if (result.message.empty() && !result.success && attempt->pid != 0) {
      bool complete = false;
      const std::optional<pam_helper::Reply> reply =
          pam_helper::parse_reply(attempt->received.data(), attempt->received.size(), complete);
      const bool exited = WIFEXITED(attempt->wait_status);
      const int code = exited ? WEXITSTATUS(attempt->wait_status) : -1;
      const bool succeeded = reply && reply->status == pam_helper::Status::Success;
      // LOCK-21: success needs the helper's word and its exit status to agree.
      const bool consistent = reply
          && (code == pam_helper::kExitSuccess || code == pam_helper::kExitFailure)
          && ((code == pam_helper::kExitSuccess) == succeeded);
      if (!attempt->received.empty() && attempt->received[0] != pam_helper::kProtocolVersion) {
        kLog.error(
            "{} speaks protocol {}, this shell {}; restart Shelly after an upgrade", helper_.string(),
            attempt->received[0], pam_helper::kProtocolVersion
        );
        result = Result{false, kStartFailed};
      } else if (!consistent) {
        kLog.warning(
            "the PAM helper failed (answer {}, exited {}, status {})", reply ? "complete" : "missing", exited, code
        );
        result = Result{false, kStartFailed};
      } else {
        switch (reply->status) {
        case pam_helper::Status::Success:
          kLog.debug("authentication succeeded");
          result = Result{true, {}};
          break;
        case pam_helper::Status::UserUnavailable:
          kLog.error("the PAM helper could not find the current user");
          result = Result{false, kUserUnavailable};
          break;
        case pam_helper::Status::StartFailed:
          kLog.error("pam_start failed ({})", reply->pam_code);
          result = Result{false, kStartFailed};
          break;
        case pam_helper::Status::Failed:
          kLog.info("authentication failed: {} ({})", reply->message, reply->pam_code);
          result = Result{false, reply->message.empty() ? kFailed : reply->message};
          break;
        }
      }
    }
    if (attempt->done) {
      Done done = std::move(attempt->done);
      done(std::move(result));
    }
  }

} // namespace shelly::services
