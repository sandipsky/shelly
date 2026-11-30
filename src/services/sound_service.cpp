#include "services/sound_service.hpp"

#include "core/log.hpp"
#include "core/paths.hpp"

#include <cstdlib>
#include <fstream>
#include <glib.h>
#include <glibmm/main.h>
#include <system_error>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"sound"};

    // SND-13: at login PipeWire may come up after the shell. The startup sound is tried
    // again this often, this many times, before it is given up.
    constexpr unsigned kStartupRetryMs = 500;
    constexpr int kStartupAttempts = 20;

    // SND-14: how long the shutdown is held for its sound at most. logind itself stops
    // waiting after InhibitDelayMaxSec, 5 s by default.
    constexpr unsigned kShutdownMaxMs = 4000;

    std::string_view name(sound::Event event) {
      switch (event) {
      case sound::Event::Startup:
        return "startup";
      case sound::Event::Shutdown:
        return "shutdown";
      case sound::Event::UsbInsert:
        return "USB device plugged in";
      case sound::Event::UsbRemove:
        return "USB device pulled out";
      case sound::Event::Notification:
        return "notification";
      }
      return "";
    }

  } // namespace

  SoundService::SoundService(Peers peers) : p_(peers) {
    for (const sound::Event event : sound::kEvents) {
      connections_.push_back(p_.config.connect(sound::key(event), [this] { follow_settings(); }));
    }
    connections_.push_back(p_.notifications.signal_event().connect(
        [this](const notifications::Notification& notification, notifications::Event event) {
          if (sound::heard(notification, event, p_.notifications.dnd(), p_.lock.active())) {
            play(sound::Event::Notification);
          }
        }
    ));
    connections_.push_back(usb_.signal_plug().connect([this](bool inserted) {
      play(inserted ? sound::Event::UsbInsert : sound::Event::UsbRemove);
    }));
    connections_.push_back(p_.login.signal_prepare_for_sleep().connect([this](bool asleep) {
      usb_.set_sleeping(asleep);
    }));
    connections_.push_back(p_.login.signal_prepare_for_shutdown().connect([this](bool starting) {
      on_shutdown(starting);
    }));

    follow_settings();
    startup();
  }

  SoundService::~SoundService() {
    startup_retry_.disconnect();
    shutdown_limit_.disconnect();
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  std::optional<std::filesystem::path> SoundService::file_of(sound::Event event) const {
    const char* home = g_get_home_dir();
    return sound::resolve(
        p_.config.snapshot().get_string(sound::key(event)), paths::data_dir(), home != nullptr ? home : ""
    );
  }

  void SoundService::play(sound::Event event, SoundPlayer::Done done) {
    const std::optional<std::filesystem::path> file = file_of(event);
    // Once the machine is shutting down only its own sound is left to play.
    if (!file || (shutting_down_ && event != sound::Event::Shutdown)) {
      if (done) {
        done(SoundPlayer::Result::Skipped);
      }
      return;
    }
    kLog.debug("{}: {}", name(event), file->string());
    player_.play(*file, std::move(done));
  }

  void SoundService::follow_settings() {
    // NFR-02: USB devices are watched only while one of their sounds is set.
    usb_.set_active(file_of(sound::Event::UsbInsert).has_value() || file_of(sound::Event::UsbRemove).has_value());
    if (shutting_down_) {
      return;
    }
    // SND-14: the delay is held only while there is a sound to play in it.
    if (file_of(sound::Event::Shutdown)) {
      p_.login.take_shutdown_delay();
    } else {
      p_.login.release_shutdown_delay();
    }
  }

  // SND-13: once for each login session, whether or not a sound is set, so that a sound
  // chosen later does not play at the next restart of the shell.
  void SoundService::startup() {
    const char* session = std::getenv("XDG_SESSION_ID");
    const std::filesystem::path marker = sound::startup_marker(paths::runtime_dir(), session != nullptr ? session : "");
    if (marker.empty()) {
      kLog.debug("no runtime directory: a first start cannot be told from a restart, no startup sound");
      return;
    }
    std::error_code error;
    if (std::filesystem::exists(marker, error)) {
      kLog.debug("Shelly has started in this session before: no startup sound");
      return;
    }
    // A touch in the runtime directory (memory), once, before the main loop runs.
    if (!std::ofstream(marker).good()) {
      kLog.debug("cannot write {}: the startup sound will play at every start", marker.string());
    }
    play_startup(0);
  }

  void SoundService::play_startup(int attempt) {
    play(sound::Event::Startup, [this, attempt](SoundPlayer::Result result) {
      if (result != SoundPlayer::Result::NoOutput || attempt + 1 >= kStartupAttempts) {
        return;
      }
      startup_retry_ = Glib::signal_timeout().connect(
          [this, attempt] {
            play_startup(attempt + 1);
            return false;
          },
          kStartupRetryMs
      );
    });
  }

  void SoundService::on_shutdown(bool starting) {
    shutting_down_ = starting;
    usb_.set_silent(starting);
    if (!starting) {
      // Called off: the delay, released for the shutdown that did not come, is taken again.
      shutdown_limit_.disconnect();
      follow_settings();
      return;
    }
    startup_retry_.disconnect();
    if (!file_of(sound::Event::Shutdown)) {
      return;
    }
    if (!p_.login.holds_shutdown_delay()) {
      kLog.debug("no shutdown delay is held: the sound may be cut short");
    }
    shutdown_limit_ = Glib::signal_timeout().connect(
        [this] {
          kLog.debug("the shutdown sound has had its {} ms", kShutdownMaxMs);
          shutdown_limit_ = sigc::connection{};
          let_shutdown_go();
          return false;
        },
        kShutdownMaxMs
    );
    play(sound::Event::Shutdown, [this](SoundPlayer::Result) { let_shutdown_go(); });
  }

  void SoundService::let_shutdown_go() {
    shutdown_limit_.disconnect();
    p_.login.release_shutdown_delay();
  }

} // namespace shelly::services
