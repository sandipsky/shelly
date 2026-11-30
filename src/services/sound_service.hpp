#pragma once

#include "core/config/store.hpp"
#include "core/sound.hpp"
#include "services/lock_service.hpp"
#include "services/login_session.hpp"
#include "services/notification_service.hpp"
#include "services/sound_player.hpp"
#include "services/usb_service.hpp"

#include <sigc++/connection.h>
#include <vector>

namespace shelly::services {

  // The event sounds (§6.11, SND-01 to SND-17): hears the five events and plays the sound
  // its setting names, if any.
  //
  //   startup        the first start of Shelly in a login session (SND-13)
  //   shutdown       logind's PrepareForShutdown, held back by a delay inhibitor while the
  //                  sound plays, at most kShutdownMaxMs (SND-14)
  //   USB            the USB service's plugs (SND-15); watched only while one of the two
  //                  sounds is set (NFR-02)
  //   notification   a new notification's toast appearing (SND-16)
  //
  // Every setting applies live (CFG-06). Without PipeWire nothing plays (SND-17).
  class SoundService {
  public:
    struct Peers {
      config::Store& config;
      NotificationService& notifications;
      LockService& lock;
      LoginSession& login;
    };

    explicit SoundService(Peers peers);
    ~SoundService();
    SoundService(const SoundService&) = delete;
    SoundService& operator=(const SoundService&) = delete;

  private:
    // The setting's file; nothing when the event has no sound.
    [[nodiscard]] std::optional<std::filesystem::path> file_of(sound::Event event) const;
    void play(sound::Event event, SoundPlayer::Done done = {});
    void follow_settings();
    void startup();
    void play_startup(int attempt);
    void on_shutdown(bool starting);
    void let_shutdown_go();

    Peers p_;
    SoundPlayer player_;
    UsbService usb_;
    bool shutting_down_ = false;
    sigc::connection startup_retry_;
    sigc::connection shutdown_limit_;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::services
