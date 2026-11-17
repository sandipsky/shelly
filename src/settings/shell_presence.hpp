#pragma once

#include <glib.h>
#include <optional>
#include <sigc++/signal.h>

namespace shelly::settings {

  // Whether the shell is running (SET-14). The shell is a unique GApplication, so while
  // it runs it owns its application ID as a name on the session bus; this watches that
  // name. Without a session bus the shell counts as not running.
  class ShellPresence {
  public:
    ShellPresence();
    ~ShellPresence();
    ShellPresence(const ShellPresence&) = delete;
    ShellPresence& operator=(const ShellPresence&) = delete;

    // Nothing until the bus has answered, which it does right after the main loop starts.
    [[nodiscard]] std::optional<bool> running() const { return running_; }

    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    void set_running(bool running);

    guint watch_ = 0;
    std::optional<bool> running_;
    sigc::signal<void()> signal_changed_;
  };

} // namespace shelly::settings
