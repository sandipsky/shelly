#pragma once

#include "compositor/backend.hpp"
#include "core/config/store.hpp"
#include "core/osd.hpp"
#include "services/audio_service.hpp"
#include "services/bluetooth_service.hpp"
#include "services/brightness_service.hpp"
#include "services/lock_keys_service.hpp"
#include "services/night_light_service.hpp"
#include "services/notification_service.hpp"
#include "services/power_profiles_service.hpp"

#include <map>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::ui {

  // The on-screen display (OSD-01 to OSD-04, MON-04; docs/parity/osd.md): a small card
  // on every output `monitors` selects (or the focused one), on the `overlay` layer with
  // the namespace "shelly-osd" (ARCH-25), never taking a click.
  //
  // It listens to the services and shows whatever changed, whoever changed it (OSD-04):
  // volume and device of the default output and input, brightness, Bluetooth power, the
  // power profile, night light, Do Not Disturb, and the lock keys. The newest change replaces what is
  // shown; the OSD hides hide_delay_ms after the last one. Surfaces exist only while it
  // shows.
  class OsdManager {
  public:
    struct Sources {
      services::AudioService& audio;
      services::BrightnessService& brightness;
      services::BluetoothService& bluetooth;
      services::PowerProfilesService& power_profiles;
      services::NotificationService& notifications;
      services::LockKeysService& lock_keys;
      services::NightLightService& night_light;
    };

    OsdManager(config::Store& config, compositor::Backend& compositor, Sources sources);
    ~OsdManager();
    OsdManager(const OsdManager&) = delete;
    OsdManager& operator=(const OsdManager&) = delete;

    // Shows `content` when the OSD and its kind are on, and the OSD is not suppressed.
    void show(const osd::Content& content);

    // LOCK-24: while the session is locked no OSD shows; one showing goes at once.
    void set_suppressed(bool suppressed);

  private:
    class OsdWindow;

    [[nodiscard]] bool kind_enabled(osd::Kind kind) const;
    void apply_style();
    void sync_lock_keys();
    void on_audio();
    void on_audio_preview(services::AudioService::Direction direction);
    void on_brightness();
    void hide();
    void close_windows();

    config::Store& config_;
    compositor::Backend& compositor_;
    Sources sources_;

    osd::AudioTracker audio_;
    osd::BrightnessTracker brightness_;
    osd::ChangeTracker<bool> bluetooth_;
    osd::ChangeTracker<std::string> profile_;
    osd::ChangeTracker<bool> dnd_;
    osd::LockKeysTracker lock_keys_;

    std::optional<osd::Content> content_;
    std::string shape_;  // Position, orientation and bar: a change rebuilds the surfaces.
    std::string target_; // The output chosen while it shows, with follow_focused_output.
    std::map<std::string, std::unique_ptr<OsdWindow>> windows_;
    bool suppressed_ = false;
    sigc::connection hide_timer_;
    sigc::connection close_timer_;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::ui
