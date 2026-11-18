#pragma once

#include "compositor/backend.hpp"
#include "core/config/store.hpp"
#include "core/wallpaper.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>
#include <vector>

namespace shelly {
  class SerialWorker;
}

namespace shelly::services {

  // The wallpaper's state and I/O (WALL-01 to WALL-08; docs/parity/wallpaper.md). No widgets
  // and no GL: the surfaces that draw the wallpaper ask it what to show and for decoded
  // pixels.
  //
  //   - Which wallpaper each output shows, chosen in the picker or by the slideshow, kept
  //     in $XDG_STATE_HOME/shelly/wallpaper.json so it survives a restart (WALL-08, point 1).
  //   - The folder of an output (wallpaper.directory, per-monitor folders) and its images.
  //   - Decoding wallpapers and thumbnails on workers (NFR-01, WALL-05), downscaled as the
  //     reference does; thumbnails cached in $XDG_CACHE_HOME/shelly/thumbnails.
  //   - The slideshow: a timer to the next change, held while a window is fullscreen when
  //     asked to (and, from M7, while the session is locked).
  class WallpaperService {
  public:
    // An output, for per-output folders and picks.
    struct Output {
      std::string connector;
      std::string description; // Description, manufacturer and model, for monitor selectors.

      bool operator==(const Output&) const = default;
    };

    // Decoded pixels: RGBA, straight alpha, rows packed (stride = width × 4).
    struct Image {
      std::vector<std::uint8_t> pixels;
      int width = 0;
      int height = 0;
      bool opaque = true; // Every alpha is 255.
    };
    using ImagePtr = std::shared_ptr<const Image>;

    WallpaperService(
        config::Store& config, compositor::Backend& compositor, std::filesystem::path state_dir,
        std::filesystem::path cache_dir
    );
    ~WallpaperService();
    WallpaperService(const WallpaperService&) = delete;
    WallpaperService& operator=(const WallpaperService&) = delete;

    // The outputs present. Call at start-up and on every hot-plug.
    void set_outputs(std::vector<Output> outputs);

    // False until the remembered wallpapers are read and, with the slideshow on, its
    // start-up pick is made: until then nothing should be drawn (WALL-08).
    [[nodiscard]] bool ready() const { return ready_; }

    // The wallpaper an output shows; empty when none is chosen (WALL-07).
    [[nodiscard]] const std::string& path_for(const std::string& connector) const;

    // The folder an output takes images from: its own with per-monitor folders, else the
    // global one ("" asks for the global one).
    [[nodiscard]] std::filesystem::path folder_for(const std::string& connector) const;

    // WPW-04: a wallpaper picked in the popup on `connector`'s output. It applies to every
    // output, or with per-monitor folders to that output only. Restarts the slideshow's
    // interval, as any change does.
    void choose(const std::string& path, const std::string& connector);

    // The image files of a folder, in natural order; on a worker. `done` runs on the main
    // loop, and never after the service is gone.
    void scan(const std::filesystem::path& folder, bool recursive, std::function<void(std::vector<std::string>)> done);

    // A wallpaper's pixels, halved while they still cover `coverage` and until neither side
    // exceeds `max_size` (0: no limit); null when the file cannot be decoded. Requests for
    // the same image share one decode.
    void
    decode(const std::string& path, wallpaper::Coverage coverage, int max_size, std::function<void(ImagePtr)> done);

    // A thumbnail that covers `width` × `height` pixels, from the cache or made and cached.
    // Skipped when `owner` has expired by the time a worker gets to it.
    void thumbnail(
        const std::string& path, int width, int height, std::weak_ptr<void> owner, std::function<void(ImagePtr)> done
    );

    // LOCK-24 (M7): the slideshow holds while the session is locked.
    void set_held(bool held);

    // The chosen wallpapers changed.
    [[nodiscard]] sigc::signal<void()>& signal_selection_changed() { return signal_selection_changed_; }
    // ready() became true.
    [[nodiscard]] sigc::signal<void()>& signal_ready() { return signal_ready_; }

  private:
    struct Pending;

    [[nodiscard]] bool enabled() const;
    [[nodiscard]] bool slideshow_on() const;
    [[nodiscard]] bool gate_open() const;
    void follow_config();
    void selection_loaded(std::optional<wallpaper::Selection> selection, std::optional<std::string> shuffle);
    void set_selection(wallpaper::Selection selection);
    void save_selection();
    void save_shuffle();
    void schedule();
    void on_timer();
    // Picks the next wallpaper for every output (or each output). `startup` is the pick at
    // start-up; ready() follows it.
    void rotate(bool startup);
    void finish_ready();

    config::Store& config_;
    compositor::Backend& compositor_;
    std::filesystem::path selection_file_;
    std::filesystem::path shuffle_file_;
    std::filesystem::path thumbnail_dir_;

    std::vector<Output> outputs_;
    wallpaper::Selection selection_;
    wallpaper::ShuffleState shuffle_;
    bool loaded_ = false; // The files have been read.
    bool ready_ = false;
    bool rotating_ = false;
    bool held_ = false;
    // When the wallpaper last changed, in GLib real time (µs); nothing before the first
    // change, which makes the slideshow due at once (the reference's -1).
    std::optional<std::int64_t> last_change_;
    sigc::connection timer_;
    std::map<std::string, std::unique_ptr<Pending>> decoding_;
    std::vector<sigc::connection> connections_;

    sigc::signal<void()> signal_selection_changed_;
    sigc::signal<void()> signal_ready_;

    // Results posted to the main loop check this before touching the service.
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
    // Long jobs give up early once the service is going away.
    std::shared_ptr<std::atomic<bool>> stopping_ = std::make_shared<std::atomic<bool>>(false);
    // Declared last, destroyed first: their queued jobs finish before the state above goes.
    std::unique_ptr<SerialWorker> io_;         // State files and folder scans.
    std::unique_ptr<SerialWorker> decoder_;    // Wallpapers.
    std::unique_ptr<SerialWorker> thumbnails_; // Thumbnails, two at a time with the next one.
    std::unique_ptr<SerialWorker> thumbnails_2_;
    std::size_t next_thumbnail_worker_ = 0;
  };

} // namespace shelly::services
