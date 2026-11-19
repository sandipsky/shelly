#pragma once

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace shelly::services {

  // Checks the user's password through shelly-pam-helper (LOCK-06, ARCH-04;
  // docs/parity/lockscreen.md, point 5). PAM never runs in the shell: each attempt starts
  // the helper, hands it the password over a socket on its standard input and reads the
  // answer from its standard output, all without blocking the main loop (NFR-01).
  //
  //   - The password is written in the call that starts the attempt and is not kept: the
  //     caller wipes its own copy afterwards (LOCK-23). Nothing here logs it.
  //   - A helper that is missing, crashes, answers garbage, or has not answered after
  //     `timeout` (it is then killed) fails the attempt. Nothing but a helper that reports
  //     success with exit status 0 counts as success (LOCK-21).
  //   - One attempt at a time.
  class PamAuthenticator {
  public:
    struct Result {
      bool success = false;
      std::string message; // What to show when it failed: PAM's own text, or ours.
    };
    using Done = std::function<void(Result)>;

    static constexpr std::chrono::milliseconds kDefaultTimeout{15000};

    explicit PamAuthenticator(std::filesystem::path helper, std::chrono::milliseconds timeout = kDefaultTimeout);
    ~PamAuthenticator();
    PamAuthenticator(const PamAuthenticator&) = delete;
    PamAuthenticator& operator=(const PamAuthenticator&) = delete;

    // The helper this shell uses: the one next to its own binary (a build tree, or a
    // prefix not on PATH) wins over the installed one (SHELLY_PAM_HELPER_PATH).
    [[nodiscard]] static std::filesystem::path find_helper();

    // Starts an attempt. False, with nothing started, while another is running; `done`
    // then never runs. Otherwise `done` runs once on the main loop, unless cancel() comes
    // first or this object is destroyed.
    bool start(std::string_view password, Done done);

    // Abandons a running attempt: the helper is killed and `done` never runs.
    void cancel();

    [[nodiscard]] bool busy() const { return attempt_ != nullptr; }

  private:
    struct Attempt;

    void finish(Result result);

    std::filesystem::path helper_;
    std::chrono::milliseconds timeout_;
    std::shared_ptr<Attempt> attempt_;
  };

} // namespace shelly::services
