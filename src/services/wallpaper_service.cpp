#include "services/wallpaper_service.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/private_file.hpp"
#include "core/serial_worker.hpp"
#include "core/tokens.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>
#include <glibmm/main.h>
#include <random>
#include <utility>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"wallpaper"};

    // The slideshow wakes at least this often while it runs, so a suspend that stopped the
    // monotonic clock is noticed within a minute of resuming (NFR-02 allows one a second).
    constexpr int kMostTimerSeconds = 60;
    // A thumbnail cache entry's key changes with this (the reference's version string).
    constexpr std::string_view kThumbnailVersion = "shelly-thumbnail-v1";
    constexpr int kThumbnailQuality = 90;
    constexpr std::size_t kStateFileLimit = std::size_t{4} << 20U;
    constexpr std::size_t kThumbnailFileLimit = std::size_t{8} << 20U;

    struct PixbufUnref {
      void operator()(GdkPixbuf* pixbuf) const {
        if (pixbuf != nullptr) {
          g_object_unref(pixbuf);
        }
      }
    };
    using Pixbuf = std::unique_ptr<GdkPixbuf, PixbufUnref>;
    using Image = WallpaperService::Image;
    using ImagePtr = WallpaperService::ImagePtr;

    float random_unit(float low, float high) {
      thread_local std::mt19937 engine{std::random_device{}()};
      std::uniform_real_distribution<float> distribution(low, std::nextafter(high, low));
      return distribution(engine);
    }

    // ---- Worker side --------------------------------------------------------------------------

    // The pixbuf's pixels as packed RGBA.
    std::shared_ptr<Image> to_image(GdkPixbuf* source) {
      if (source == nullptr) {
        return nullptr;
      }
      const bool had_alpha = gdk_pixbuf_get_has_alpha(source) != 0;
      Pixbuf with_alpha;
      GdkPixbuf* pixbuf = source;
      if (!had_alpha) {
        with_alpha.reset(gdk_pixbuf_add_alpha(source, FALSE, 0, 0, 0));
        if (!with_alpha) {
          return nullptr;
        }
        pixbuf = with_alpha.get();
      }
      if (gdk_pixbuf_get_n_channels(pixbuf) != 4 || gdk_pixbuf_get_bits_per_sample(pixbuf) != 8) {
        return nullptr;
      }
      auto image = std::make_shared<Image>();
      image->width = gdk_pixbuf_get_width(pixbuf);
      image->height = gdk_pixbuf_get_height(pixbuf);
      if (image->width <= 0 || image->height <= 0) {
        return nullptr;
      }
      const auto row = static_cast<std::size_t>(image->width) * 4U;
      const auto stride = static_cast<std::size_t>(gdk_pixbuf_get_rowstride(pixbuf));
      const guint8* pixels = gdk_pixbuf_read_pixels(pixbuf);
      image->pixels.resize(row * static_cast<std::size_t>(image->height));
      bool opaque = true;
      for (int y = 0; y < image->height; ++y) {
        const guint8* from = pixels + (static_cast<std::size_t>(y) * stride);
        std::uint8_t* to = image->pixels.data() + (static_cast<std::size_t>(y) * row);
        std::copy_n(from, row, to);
        if (had_alpha && opaque) {
          for (std::size_t x = 3; x < row; x += 4) {
            if (to[x] != 0xFF) {
              opaque = false;
              break;
            }
          }
        }
      }
      image->opaque = opaque;
      return image;
    }

    // WALL-05, docs/parity/wallpaper.md point 9: decoded straight at the size the reference's
    // halving would reach, which the JPEG loader does far faster than a full decode; halved
    // further if the loader gave more, and until it fits the GL's texture limit.
    ImagePtr decode_wallpaper(const std::string& path, wallpaper::Coverage coverage, int max_size) {
      int width = 0;
      int height = 0;
      gdk_pixbuf_get_file_info(path.c_str(), &width, &height);
      int level = 0;
      if (width > 0 && height > 0) {
        level = wallpaper::reduction_level(width, height, coverage);
        while (max_size > 0 && ((width >> level) > max_size || (height >> level) > max_size)) {
          ++level;
        }
      }
      GError* error = nullptr;
      Pixbuf pixbuf{
          level > 0 ? gdk_pixbuf_new_from_file_at_scale(path.c_str(), width >> level, height >> level, FALSE, &error)
                    : gdk_pixbuf_new_from_file(path.c_str(), &error)
      };
      if (!pixbuf) {
        kLog.warning("cannot decode {}: {}", path, error != nullptr ? error->message : "unknown error");
        g_clear_error(&error);
        return nullptr;
      }
      Pixbuf oriented{gdk_pixbuf_apply_embedded_orientation(pixbuf.get())};
      std::shared_ptr<Image> image = to_image(oriented ? oriented.get() : pixbuf.get());
      if (!image) {
        kLog.warning("cannot use the pixels of {}", path);
        return nullptr;
      }
      int stride = image->width * 4;
      while (wallpaper::reduction_level(image->width, image->height, coverage) > 0
             || (max_size > 0 && (image->width > max_size || image->height > max_size))) {
        if (image->width < 2 || image->height < 2) {
          break;
        }
        wallpaper::halve_in_place(image->pixels, image->width, image->height, stride);
      }
      kLog.debug("decoded {} at {}x{}", path, image->width, image->height);
      return image;
    }

    std::string hash_hex(std::string_view text) {
      std::uint64_t hash = 14695981039346656037ULL; // FNV-1a, as the reference names its thumbnails.
      for (const char c : text) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 1099511628211ULL;
      }
      return std::format("{:016x}", hash);
    }

    std::optional<std::filesystem::path>
    thumbnail_file(const std::filesystem::path& directory, const std::string& path, int width, int height) {
      std::error_code error;
      const auto size = std::filesystem::file_size(path, error);
      if (error) {
        return std::nullopt;
      }
      const auto modified = std::filesystem::last_write_time(path, error);
      if (error) {
        return std::nullopt;
      }
      const std::string key = std::format(
          "{}\n{}\n{}\n{}x{}\n{}", path, size, static_cast<long long>(modified.time_since_epoch().count()), width,
          height, kThumbnailVersion
      );
      return directory / (hash_hex(key) + ".jpg");
    }

    // docs/parity/wallpaper.md point 10: a thumbnail covering width × height, opaque, cached
    // as JPEG.
    ImagePtr make_thumbnail(const std::filesystem::path& directory, const std::string& path, int width, int height) {
      const std::optional<std::filesystem::path> cached = thumbnail_file(directory, path, width, height);
      if (cached) {
        std::error_code error;
        if (std::filesystem::exists(*cached, error)) {
          if (Pixbuf pixbuf{gdk_pixbuf_new_from_file(cached->c_str(), nullptr)}) {
            return to_image(pixbuf.get());
          }
          std::filesystem::remove(*cached, error); // Damaged: made again below.
        }
      }

      int source_width = 0;
      int source_height = 0;
      gdk_pixbuf_get_file_info(path.c_str(), &source_width, &source_height);
      Pixbuf pixbuf;
      if (source_width > 0 && source_height > 0) {
        const double scale = std::min(
            1.0, std::max(static_cast<double>(width) / source_width, static_cast<double>(height) / source_height)
        );
        const int scaled_width = std::max(1, static_cast<int>(std::lround(source_width * scale)));
        const int scaled_height = std::max(1, static_cast<int>(std::lround(source_height * scale)));
        pixbuf.reset(gdk_pixbuf_new_from_file_at_scale(path.c_str(), scaled_width, scaled_height, FALSE, nullptr));
      } else {
        pixbuf.reset(gdk_pixbuf_new_from_file(path.c_str(), nullptr));
      }
      if (!pixbuf) {
        return nullptr;
      }
      Pixbuf oriented{gdk_pixbuf_apply_embedded_orientation(pixbuf.get())};
      GdkPixbuf* source = oriented ? oriented.get() : pixbuf.get();

      // Opaque, over the surface colour, as the reference drops alpha for its cache.
      const int out_width = gdk_pixbuf_get_width(source);
      const int out_height = gdk_pixbuf_get_height(source);
      Pixbuf flat{gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, out_width, out_height)};
      if (!flat) {
        return nullptr;
      }
      const Rgba fill = tokens::color_for_role("surface").value_or(Rgba{});
      gdk_pixbuf_fill(
          flat.get(),
          (static_cast<guint32>(fill.r) << 24U)
              | (static_cast<guint32>(fill.g) << 16U)
              | (static_cast<guint32>(fill.b) << 8U)
              | 0xFFU
      );
      gdk_pixbuf_composite(
          source, flat.get(), 0, 0, out_width, out_height, 0.0, 0.0, 1.0, 1.0, GDK_INTERP_NEAREST, 255
      );

      if (cached) {
        gchar* buffer = nullptr;
        gsize size = 0;
        const std::string quality = std::to_string(kThumbnailQuality);
        if (gdk_pixbuf_save_to_buffer(flat.get(), &buffer, &size, "jpeg", nullptr, "quality", quality.c_str(), nullptr)
            != 0) {
          private_file::write(*cached, std::string_view(buffer, size));
        }
        g_free(buffer);
      }
      return to_image(flat.get());
    }

  } // namespace

  struct WallpaperService::Pending {
    std::vector<std::function<void(ImagePtr)>> waiting;
  };

  WallpaperService::WallpaperService(
      config::Store& config, compositor::Backend& compositor, std::filesystem::path state_dir,
      std::filesystem::path cache_dir
  )
      : config_(config), compositor_(compositor), selection_file_(state_dir / "wallpaper.json"),
        shuffle_file_(state_dir / "wallpaper-shuffle.json"), thumbnail_dir_(cache_dir / "thumbnails"),
        io_(std::make_unique<SerialWorker>()), decoder_(std::make_unique<SerialWorker>()),
        thumbnails_(std::make_unique<SerialWorker>()), thumbnails_2_(std::make_unique<SerialWorker>()) {
    for (const char* key :
         {"wallpaper.enabled", "wallpaper.automation.enabled", "wallpaper.automation.interval_seconds",
          "wallpaper.automation.pause_on_fullscreen"}) {
      connections_.push_back(config_.connect(key, [this] { follow_config(); }));
    }
    connections_.push_back(compositor_.signal_fullscreen_changed().connect([this] {
      // A switch that came due while a window was fullscreen happens now (the reference).
      if (gate_open()) {
        schedule();
      }
    }));

    // WALL-08: read what was chosen before; nothing is drawn until then.
    GMainContext* context = g_main_context_default();
    std::weak_ptr<int> alive = alive_;
    io_->post([this, context, alive, selection_file = selection_file_, shuffle_file = shuffle_file_] {
      std::optional<wallpaper::Selection> selection;
      if (const std::optional<std::string> text = private_file::read(selection_file, kStateFileLimit)) {
        selection = wallpaper::Selection::from_json(*text);
        if (!selection) {
          kLog.warning("{} cannot be read; no wallpaper is remembered", selection_file.string());
        }
      }
      std::optional<std::string> shuffle = private_file::read(shuffle_file, kStateFileLimit);
      post_to_main_context(context, [this, alive, selection = std::move(selection), shuffle = std::move(shuffle)] {
        if (!alive.expired()) {
          selection_loaded(selection, shuffle);
        }
      });
    });
  }

  WallpaperService::~WallpaperService() {
    stopping_->store(true);
    timer_.disconnect();
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    compositor_.watch_fullscreen(false);
  }

  bool WallpaperService::enabled() const { return config_.snapshot().get_bool("wallpaper.enabled"); }

  bool WallpaperService::slideshow_on() const {
    return enabled() && config_.snapshot().get_bool("wallpaper.automation.enabled");
  }

  bool WallpaperService::gate_open() const {
    if (held_) {
      return false;
    }
    return !config_.snapshot().get_bool("wallpaper.automation.pause_on_fullscreen")
        || !compositor_.any_window_fullscreen();
  }

  void WallpaperService::set_outputs(std::vector<Output> outputs) { outputs_ = std::move(outputs); }

  const std::string& WallpaperService::path_for(const std::string& connector) const {
    return selection_.path_for(connector);
  }

  std::filesystem::path WallpaperService::folder_for(const std::string& connector) const {
    const config::Snapshot& snapshot = config_.snapshot();
    const std::filesystem::path home = g_get_home_dir();
    if (!connector.empty() && snapshot.get_bool("wallpaper.per_monitor_directories")) {
      const auto output = std::ranges::find(outputs_, connector, &Output::connector);
      const std::string description = output != outputs_.end() ? output->description : std::string{};
      for (const config::Member& member : snapshot.members("wallpaper.monitor")) {
        if (wallpaper::selects(member.name, connector, description)) {
          const std::string& folder = member.get_string("directory");
          if (!folder.empty()) {
            return wallpaper::expand_home(folder, home);
          }
          break;
        }
      }
    }
    const std::string& folder = snapshot.get_string("wallpaper.directory");
    return folder.empty() ? wallpaper::pictures_folder() : wallpaper::expand_home(folder, home);
  }

  void WallpaperService::selection_loaded(
      std::optional<wallpaper::Selection> selection, std::optional<std::string> shuffle
  ) {
    loaded_ = true;
    if (selection) {
      selection_ = std::move(*selection);
    }
    if (shuffle && !shuffle_.from_json(*shuffle)) {
      kLog.debug("the slideshow's shuffle memory is not usable; starting afresh");
    }
    kLog.debug(
        "remembered wallpaper: \"{}\" and {} for single outputs", selection_.fallback, selection_.outputs.size()
    );
    if (slideshow_on() && !outputs_.empty()) {
      // The reference picks a new wallpaper at start-up when the slideshow is on.
      rotate(true);
      return;
    }
    finish_ready();
  }

  void WallpaperService::finish_ready() {
    const bool was = ready_;
    ready_ = true;
    follow_config();
    if (!was) {
      signal_ready_.emit();
    }
  }

  void WallpaperService::follow_config() {
    // The fullscreen watch only while it can matter (NFR-02, point 13).
    compositor_.watch_fullscreen(
        slideshow_on() && config_.snapshot().get_bool("wallpaper.automation.pause_on_fullscreen")
    );
    schedule();
  }

  void WallpaperService::set_held(bool held) {
    if (held != held_) {
      held_ = held;
      schedule();
    }
  }

  void WallpaperService::choose(const std::string& path, const std::string& connector) {
    wallpaper::Selection next = selection_;
    const bool one_output = !connector.empty() && config_.snapshot().get_bool("wallpaper.per_monitor_directories");
    if (one_output) {
      next.outputs[connector] = path;
    } else {
      // Every output: their own paths would win over the default (the reference writes
      // every connected output for the same reason).
      next.fallback = path;
      next.outputs.clear();
    }
    kLog.debug("chosen {} for {}", path, one_output ? connector : std::string{"every output"});
    set_selection(std::move(next));
  }

  void WallpaperService::set_selection(wallpaper::Selection selection) {
    // Any change restarts the slideshow's interval (the reference).
    last_change_ = g_get_real_time();
    if (selection == selection_) {
      schedule();
      return;
    }
    selection_ = std::move(selection);
    save_selection();
    signal_selection_changed_.emit();
    schedule();
  }

  void WallpaperService::save_selection() {
    io_->post([file = selection_file_, text = selection_.to_json()] {
      if (!private_file::write(file, text)) {
        kLog.warning("cannot write {}", file.string());
      }
    });
  }

  void WallpaperService::save_shuffle() {
    io_->post([file = shuffle_file_, text = shuffle_.to_json()] { private_file::write(file, text); });
  }

  // ---- The slideshow --------------------------------------------------------------------------

  void WallpaperService::schedule() {
    timer_.disconnect();
    if (!ready_ || rotating_ || !slideshow_on() || !gate_open()) {
      return;
    }
    const std::int64_t interval =
        std::max<std::int64_t>(1, config_.snapshot().get_int("wallpaper.automation.interval_seconds"));
    std::int64_t wait = 0;
    if (last_change_) {
      const std::int64_t elapsed = (g_get_real_time() - *last_change_) / G_USEC_PER_SEC;
      wait = std::max<std::int64_t>(0, interval - elapsed);
    }
    if (wait == 0) {
      // Due now: from an idle callback, never from inside whatever called schedule().
      timer_ = Glib::signal_idle().connect([this] {
        on_timer();
        return false;
      });
      return;
    }
    const auto seconds = static_cast<unsigned>(std::min<std::int64_t>(wait, kMostTimerSeconds));
    timer_ = Glib::signal_timeout().connect_seconds(
        [this] {
          on_timer();
          return false;
        },
        seconds
    );
  }

  void WallpaperService::on_timer() {
    timer_.disconnect();
    if (!slideshow_on() || !gate_open()) {
      return;
    }
    if (last_change_) {
      const std::int64_t interval = config_.snapshot().get_int("wallpaper.automation.interval_seconds");
      if ((g_get_real_time() - *last_change_) / G_USEC_PER_SEC < interval) {
        schedule(); // Woken early (the timer never sleeps more than a minute).
        return;
      }
    }
    rotate(false);
  }

  void WallpaperService::rotate(bool startup) {
    if (rotating_) {
      return;
    }
    rotating_ = true;
    timer_.disconnect();

    // Which folders to list, and for whom: each output with per-monitor folders, else one
    // pick for every output.
    const bool per_output = config_.snapshot().get_bool("wallpaper.per_monitor_directories");
    std::vector<std::pair<std::string, std::filesystem::path>> targets; // connector ("" = all), folder
    if (per_output) {
      for (const Output& output : outputs_) {
        targets.emplace_back(output.connector, folder_for(output.connector));
      }
    } else {
      targets.emplace_back(std::string{}, folder_for({}));
    }
    const bool recursive = config_.snapshot().get_bool("wallpaper.automation.recursive");

    GMainContext* context = g_main_context_default();
    std::weak_ptr<int> alive = alive_;
    io_->post([this, context, alive, targets, recursive, startup] {
      std::vector<std::vector<std::string>> candidates;
      for (const auto& target : targets) {
        candidates.push_back(wallpaper::list_images(target.second, recursive));
      }
      post_to_main_context(context, [this, alive, targets, candidates = std::move(candidates), startup] {
        if (alive.expired()) {
          return;
        }
        rotating_ = false;
        const bool alphabetical = config_.snapshot().get_string("wallpaper.automation.order") == "alphabetical";
        wallpaper::Selection next = selection_;
        bool shuffled = false;
        for (std::size_t i = 0; i < targets.size(); ++i) {
          const auto& [connector, folder] = targets[i];
          if (candidates[i].empty()) {
            kLog.debug("slideshow: no images in {}", folder.string());
            continue;
          }
          const std::string current = connector.empty() ? next.fallback : next.path_for(connector);
          std::string picked;
          if (alphabetical) {
            picked = wallpaper::pick_alphabetical(candidates[i], current);
          } else {
            const std::string scope = connector.empty() ? std::string{"global"} : "output:" + connector;
            picked = shuffle_.pick(scope, folder.string(), candidates[i], current, random_unit(0.0F, 1.0F));
            shuffled = true;
          }
          if (picked.empty() || picked == current) {
            continue;
          }
          kLog.debug("slideshow: {} for {}", picked, connector.empty() ? "every output" : connector);
          if (connector.empty()) {
            next.fallback = picked;
            next.outputs.clear();
          } else {
            next.outputs[connector] = picked;
          }
        }
        if (shuffled) {
          save_shuffle();
        }
        // Tried, changed or not: the next attempt is a full interval away (the reference).
        set_selection(std::move(next));
        if (startup) {
          finish_ready();
        }
      });
    });
  }

  // ---- Folders and images ---------------------------------------------------------------------

  void WallpaperService::scan(
      const std::filesystem::path& folder, bool recursive, std::function<void(std::vector<std::string>)> done
  ) {
    GMainContext* context = g_main_context_default();
    std::weak_ptr<int> alive = alive_;
    io_->post([context, alive, folder, recursive, done = std::move(done)]() mutable {
      std::vector<std::string> images = wallpaper::list_images(folder, recursive);
      post_to_main_context(context, [alive, images = std::move(images), done = std::move(done)]() mutable {
        if (!alive.expired()) {
          done(std::move(images));
        }
      });
    });
  }

  void WallpaperService::decode(
      const std::string& path, wallpaper::Coverage coverage, int max_size, std::function<void(ImagePtr)> done
  ) {
    const std::string key = std::format("{}\n{}x{}\n{}", path, coverage.width, coverage.height, max_size);
    if (const auto found = decoding_.find(key); found != decoding_.end()) {
      found->second->waiting.push_back(std::move(done));
      return;
    }
    auto pending = std::make_unique<Pending>();
    pending->waiting.push_back(std::move(done));
    decoding_.emplace(key, std::move(pending));

    GMainContext* context = g_main_context_default();
    std::weak_ptr<int> alive = alive_;
    std::shared_ptr<std::atomic<bool>> stopping = stopping_;
    decoder_->post([this, context, alive, stopping, key, path, coverage, max_size] {
      if (stopping->load()) {
        return;
      }
      ImagePtr image = decode_wallpaper(path, coverage, max_size);
      post_to_main_context(context, [this, alive, key, image = std::move(image)] {
        if (alive.expired()) {
          return;
        }
        const auto found = decoding_.find(key);
        if (found == decoding_.end()) {
          return;
        }
        std::unique_ptr<Pending> finished = std::move(found->second);
        decoding_.erase(found);
        for (std::function<void(ImagePtr)>& callback : finished->waiting) {
          callback(image);
        }
      });
    });
  }

  void WallpaperService::thumbnail(
      const std::string& path, int width, int height, std::weak_ptr<void> owner, std::function<void(ImagePtr)> done
  ) {
    GMainContext* context = g_main_context_default();
    std::weak_ptr<int> alive = alive_;
    std::shared_ptr<std::atomic<bool>> stopping = stopping_;
    SerialWorker& worker = (next_thumbnail_worker_++ % 2 == 0) ? *thumbnails_ : *thumbnails_2_;
    worker.post([context, alive, stopping, owner, directory = thumbnail_dir_, path, width, height,
                 done = std::move(done)]() mutable {
      if (stopping->load() || owner.expired()) {
        return; // The tile that asked is gone (the picker closed).
      }
      ImagePtr image = make_thumbnail(directory, path, width, height);
      post_to_main_context(context, [alive, owner, image = std::move(image), done = std::move(done)] {
        if (!alive.expired() && !owner.expired()) {
          done(image);
        }
      });
    });
  }

} // namespace shelly::services
