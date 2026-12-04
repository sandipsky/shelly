#pragma once

#include <cstdint>
#include <giomm/filemonitor.h>
#include <memory>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>
#include <utility>
#include <vector>

using WpCore = struct _WpCore;
using WpObjectManager = struct _WpObjectManager;
using WpPlugin = struct _WpPlugin;
using WpPipewireObject = struct _WpPipewireObject;

namespace shelly::services {

  // The default output or input device as the audio widget and popup show it.
  struct AudioDevice {
    bool present = false; // A default device exists, and the mixer has reported its level.
    std::uint32_t id = 0; // PipeWire global id.
    std::string label;    // node.description, else node.nick, else node.name.
    double level = 0.0;   // Perceptual scale: 1.0 is 100 %. May exceed 1.0 when set elsewhere.
    bool muted = false;
    bool headphones = false; // The output only: headphones or a headset, wired or not (AUD-05).

    bool operator==(const AudioDevice&) const = default;
  };

  // Volume and mute of the default output and input (AUD-02 to AUD-04;
  // docs/parity/audio.md).
  //
  // Ported from the reference's audio service and its WirePlumber mixer, on WirePlumber's
  // client library alone (D127): one connection on GTK's own main loop, with
  //   - an object manager for the nodes (their names),
  //   - one for the devices, with their active routes (whether the output is headphones),
  //   - WirePlumber's default-nodes-api for the default sink and source,
  //   - WirePlumber's mixer-api for every level and mute read and write, on the cubic
  //     scale, exactly as the reference and wpctl.
  //
  // PipeWire may be missing, start late or restart (NFR-04, ARCH-13): the service then
  // reports itself unavailable and reconnects with the reference's backoff, 250 ms
  // doubling to 5 s. Nothing blocks the main loop beyond the local socket connect.
  class AudioService {
  public:
    enum class Direction { Output, Input };

    AudioService();
    ~AudioService();
    AudioService(const AudioService&) = delete;
    AudioService& operator=(const AudioService&) = delete;

    // Connected, and both WirePlumber modules active (WGT-03 otherwise).
    [[nodiscard]] bool available() const { return ready_; }

    [[nodiscard]] const AudioDevice& output() const { return output_; }
    [[nodiscard]] const AudioDevice& input() const { return input_; }
    [[nodiscard]] const AudioDevice& device(Direction direction) const {
      return direction == Direction::Output ? output_ : input_;
    }

    // Sets the level of the default device, clamped to 0 to 100 % (AUD-02).
    void set_level(Direction direction, double level);
    void set_muted(Direction direction, bool muted);

    // AUD-02: `steps` wheel steps on the output level; positive is louder.
    void scroll_output(int steps);

    // Something shown changed.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }
    // A level or mute was written from Shelly: what the volume OSD will show (OSD-04, M5).
    [[nodiscard]] sigc::signal<void(Direction)>& signal_preview() { return signal_preview_; }

  private:
    struct Pending;

    void connect();
    void disconnect(bool reconnect);
    void schedule_reconnect();
    // NFR-02: wait for PipeWire's socket to appear instead of retrying on a timer. False
    // when there is no runtime directory to watch.
    bool watch_for_socket();
    void on_component_loaded(bool mixer, bool ok);
    void on_plugin_activated(bool mixer, bool ok);
    void refresh();
    [[nodiscard]] AudioDevice read_default(const char* media_class) const;
    // AUD-05: the sink `node` plays through headphones or a headset.
    [[nodiscard]] bool plays_on_headphones(WpPipewireObject* node) const;

    WpCore* core_ = nullptr;
    WpObjectManager* nodes_ = nullptr;
    WpObjectManager* devices_ = nullptr;
    WpPlugin* mixer_ = nullptr;
    WpPlugin* defaults_ = nullptr;
    std::vector<std::pair<void*, unsigned long>> handlers_; // GObject instance and handler id.
    bool mixer_ready_ = false;
    bool defaults_ready_ = false;
    bool ready_ = false;
    unsigned int generation_ = 0; // Bumped on every disconnect: late completions are dropped.

    AudioDevice output_;
    AudioDevice input_;

    // AUD-02: the level the last scroll asked for, and when.
    double scroll_target_ = 0.0;
    std::int64_t scroll_at_ms_ = 0;
    int scroll_direction_ = 0;

    unsigned int reconnect_delay_ms_;
    sigc::connection reconnect_;
    Glib::RefPtr<Gio::FileMonitor> socket_monitor_; // While PipeWire is away (NFR-02).
    bool absence_logged_ = false;                   // Once per absence (NFR-07).
    sigc::connection watchdog_;
    std::shared_ptr<bool> alive_;
    sigc::signal<void()> signal_changed_;
    sigc::signal<void(Direction)> signal_preview_;
  };

} // namespace shelly::services
