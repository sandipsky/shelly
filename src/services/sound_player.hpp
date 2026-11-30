#pragma once

#include "core/serial_worker.hpp"
#include "core/sound.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

using WpCore = struct _WpCore;

namespace shelly::services {

  // Plays WAV files through PipeWire (§6.11, SND-11, SND-12): each sound is a playback
  // stream of its own with the role of a notification, on the default output, with the
  // file's own format; PipeWire converts, mixes and applies the system volume.
  //
  //   - The connection is WirePlumber's, on GTK's main loop, as the audio service's; it is
  //     made with the first sound and made again after PipeWire went away. No stream runs
  //     in a realtime thread: the samples are handed over on the main loop.
  //   - Files are read and parsed on a worker (NFR-01).
  //   - A file that is still loading or playing is not started a second time.
  //   - Without PipeWire nothing plays and nothing fails (NFR-04, SND-17).
  class SoundPlayer {
  public:
    enum class Result {
      Played,     // To its end.
      Skipped,    // The same file was already playing.
      Unreadable, // Not a file this player can play; logged.
      NoOutput,   // PipeWire is away, or nothing took the sound.
    };
    using Done = std::function<void(Result)>;

    SoundPlayer();
    ~SoundPlayer();
    SoundPlayer(const SoundPlayer&) = delete;
    SoundPlayer& operator=(const SoundPlayer&) = delete;

    // Plays `file` once. `done` runs on the main loop when the sound has ended or could
    // not be played; never after the player is destroyed.
    void play(const std::filesystem::path& file, Done done = {});

    // Reads `file` as play() would and reports why it cannot be played; an empty text
    // when it can. For Settings, before a file is stored (SND-11).
    void check(const std::filesystem::path& file, std::function<void(std::string)> done);

  private:
    struct Stream;

    [[nodiscard]] bool connect();
    void drop_connection();
    void start(const std::filesystem::path& file, sound::Wave wave, Done done);
    // Ends a stream from one of its own events: the rest happens on the next turn of the
    // loop, outside PipeWire's callback.
    void finish_later(Stream& stream, Result result);
    void finish(Stream* stream, Result result);

    WpCore* core_ = nullptr;
    unsigned long disconnected_handler_ = 0;
    std::vector<std::unique_ptr<Stream>> streams_;
    std::set<std::filesystem::path> loading_;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
    SerialWorker worker_; // Last: its jobs are done before anything above goes.
  };

} // namespace shelly::services
