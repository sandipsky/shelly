#include "services/sound_player.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "services/wireplumber.hpp"

#include <algorithm>
#include <cstring>
#include <format>
#include <glibmm/main.h>
#include <pipewire/pipewire.h>
#include <sigc++/connection.h>
#include <spa/param/audio/raw-utils.h>
#include <spa/pod/builder.h>
#include <wp/wp.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"sound"};

    // A stream that no output takes (no device, no session manager) would wait for ever:
    // it is given up this long after the sound should have ended.
    constexpr unsigned kNoOutputGraceMs = 10000;

    spa_audio_format spa_format(sound::Format format) {
      switch (format) {
      case sound::Format::U8:
        return SPA_AUDIO_FORMAT_U8;
      case sound::Format::S16:
        return SPA_AUDIO_FORMAT_S16_LE;
      case sound::Format::S24:
        return SPA_AUDIO_FORMAT_S24_LE;
      case sound::Format::S32:
        return SPA_AUDIO_FORMAT_S32_LE;
      case sound::Format::F32:
        return SPA_AUDIO_FORMAT_F32_LE;
      case sound::Format::F64:
        return SPA_AUDIO_FORMAT_F64_LE;
      }
      return SPA_AUDIO_FORMAT_UNKNOWN;
    }

    // WAV's own channel order for the usual layouts, so PipeWire can mix a sound down or
    // up to whatever the output has.
    void set_positions(spa_audio_info_raw& info) {
      static constexpr spa_audio_channel kLayouts[sound::kMaxChannels][sound::kMaxChannels] = {
          {SPA_AUDIO_CHANNEL_MONO},
          {SPA_AUDIO_CHANNEL_FL, SPA_AUDIO_CHANNEL_FR},
          {SPA_AUDIO_CHANNEL_FL, SPA_AUDIO_CHANNEL_FR, SPA_AUDIO_CHANNEL_FC},
          {SPA_AUDIO_CHANNEL_FL, SPA_AUDIO_CHANNEL_FR, SPA_AUDIO_CHANNEL_RL, SPA_AUDIO_CHANNEL_RR},
          {SPA_AUDIO_CHANNEL_FL, SPA_AUDIO_CHANNEL_FR, SPA_AUDIO_CHANNEL_FC, SPA_AUDIO_CHANNEL_RL,
           SPA_AUDIO_CHANNEL_RR},
          {SPA_AUDIO_CHANNEL_FL, SPA_AUDIO_CHANNEL_FR, SPA_AUDIO_CHANNEL_FC, SPA_AUDIO_CHANNEL_LFE,
           SPA_AUDIO_CHANNEL_RL, SPA_AUDIO_CHANNEL_RR},
          {SPA_AUDIO_CHANNEL_FL, SPA_AUDIO_CHANNEL_FR, SPA_AUDIO_CHANNEL_FC, SPA_AUDIO_CHANNEL_LFE,
           SPA_AUDIO_CHANNEL_RC, SPA_AUDIO_CHANNEL_SL, SPA_AUDIO_CHANNEL_SR},
          {SPA_AUDIO_CHANNEL_FL, SPA_AUDIO_CHANNEL_FR, SPA_AUDIO_CHANNEL_FC, SPA_AUDIO_CHANNEL_LFE,
           SPA_AUDIO_CHANNEL_RL, SPA_AUDIO_CHANNEL_RR, SPA_AUDIO_CHANNEL_SL, SPA_AUDIO_CHANNEL_SR},
      };
      for (std::uint32_t i = 0; i < info.channels; ++i) {
        info.position[i] = kLayouts[info.channels - 1][i];
      }
    }

  } // namespace

  struct SoundPlayer::Stream {
    SoundPlayer* owner = nullptr;
    std::filesystem::path file;
    sound::Wave wave;
    std::size_t position = 0; // Bytes of `wave.data` handed over.
    pw_stream* handle = nullptr;
    spa_hook listener{};
    bool draining = false; // Everything is handed over; waiting for it to be played out.
    bool finishing = false;
    Done done;
    sigc::connection watchdog;

    static void on_state_changed(void* data, pw_stream_state, pw_stream_state state, const char* error) {
      auto* self = static_cast<Stream*>(data);
      if (state == PW_STREAM_STATE_ERROR) {
        kLog.warning("cannot play {}: {}", self->file.string(), error != nullptr ? error : "the stream failed");
        self->owner->finish_later(*self, Result::NoOutput);
      }
    }

    // On the main loop (the stream is not marked for realtime processing): hand over as
    // much of the sound as this buffer takes; at the end, ask for what is queued to be
    // played out.
    static void on_process(void* data) {
      auto* self = static_cast<Stream*>(data);
      if (self->finishing || self->draining) {
        return;
      }
      pw_buffer* buffer = pw_stream_dequeue_buffer(self->handle);
      if (buffer == nullptr) {
        return;
      }
      spa_data& target = buffer->buffer->datas[0];
      if (target.data == nullptr) {
        return;
      }
      const std::size_t frame = self->wave.frame_bytes();
      const std::size_t left = (self->wave.data.size() - self->position) / frame;
      if (left == 0) {
        // As pw-cat does at the end of its file: nothing more to queue, drain.
        self->draining = true;
        pw_stream_flush(self->handle, true);
        return;
      }
      std::size_t frames = target.maxsize / frame;
      if (buffer->requested != 0) {
        frames = std::min<std::size_t>(frames, buffer->requested);
      }
      frames = std::min(frames, left);
      std::memcpy(target.data, self->wave.data.data() + self->position, frames * frame);
      self->position += frames * frame;
      target.chunk->offset = 0;
      target.chunk->stride = static_cast<std::int32_t>(frame);
      target.chunk->size = static_cast<std::uint32_t>(frames * frame);
      buffer->size = frames;
      pw_stream_queue_buffer(self->handle, buffer);
    }

    static void on_drained(void* data) {
      auto* self = static_cast<Stream*>(data);
      self->owner->finish_later(*self, Result::Played);
    }

    static const pw_stream_events& events() {
      static const pw_stream_events kEvents = [] {
        pw_stream_events events{};
        events.version = PW_VERSION_STREAM_EVENTS;
        events.state_changed = &Stream::on_state_changed;
        events.process = &Stream::on_process;
        events.drained = &Stream::on_drained;
        return events;
      }();
      return kEvents;
    }
  };

  SoundPlayer::SoundPlayer() = default;

  SoundPlayer::~SoundPlayer() {
    alive_.reset();
    drop_connection();
  }

  bool SoundPlayer::connect() {
    if (core_ != nullptr && wp_core_is_connected(core_) != FALSE) {
      return true;
    }
    drop_connection();
    ensure_wireplumber();
    // module.rt off, as the audio service has it (docs/parity/audio.md, "Objects and keys").
    core_ =
        wp_core_new(nullptr, nullptr, wp_properties_new("module.rt", "false", "application.name", "Shelly", nullptr));
    if (core_ == nullptr) {
      return false;
    }
    const auto on_disconnected = +[](WpCore*, gpointer data) {
      auto* self = static_cast<SoundPlayer*>(data);
      // Not from inside the core's own signal: tear down on the next turn of the loop.
      Glib::signal_idle().connect_once([self, alive = std::weak_ptr<bool>{self->alive_}] {
        if (!alive.expired()) {
          kLog.debug("PipeWire went away");
          self->drop_connection();
        }
      });
    };
    disconnected_handler_ = g_signal_connect(core_, "disconnected", G_CALLBACK(on_disconnected), this);
    if (wp_core_connect(core_) == FALSE) {
      drop_connection();
      return false;
    }
    return true;
  }

  // Ends every sound unheard and lets the connection go.
  void SoundPlayer::drop_connection() {
    while (!streams_.empty()) {
      finish(streams_.back().get(), Result::NoOutput);
    }
    if (core_ == nullptr) {
      return;
    }
    if (disconnected_handler_ != 0) {
      g_signal_handler_disconnect(core_, disconnected_handler_);
      disconnected_handler_ = 0;
    }
    if (wp_core_is_connected(core_) != FALSE) {
      wp_core_disconnect(core_);
    }
    g_object_unref(core_);
    core_ = nullptr;
  }

  void SoundPlayer::play(const std::filesystem::path& file, Done done) {
    const bool playing =
        std::ranges::any_of(streams_, [&file](const std::unique_ptr<Stream>& stream) { return stream->file == file; });
    if (playing || loading_.contains(file)) {
      if (done) {
        done(Result::Skipped); // SND-12
      }
      return;
    }
    loading_.insert(file);
    worker_.post([this, file, done = std::move(done), alive = std::weak_ptr<bool>{alive_}]() mutable {
      auto loaded = std::make_shared<sound::Loaded>(sound::load(file));
      post_to_main_context(g_main_context_default(), [this, file, loaded, done = std::move(done), alive] {
        if (alive.expired()) {
          return;
        }
        loading_.erase(file);
        if (!loaded->wave) {
          kLog.warning_once(file.string(), std::format("cannot play {}: {}", file.string(), loaded->error));
          if (done) {
            done(Result::Unreadable);
          }
          return;
        }
        start(file, std::move(*loaded->wave), done);
      });
    });
  }

  void SoundPlayer::check(const std::filesystem::path& file, std::function<void(std::string)> done) {
    worker_.post([file, done = std::move(done), alive = std::weak_ptr<bool>{alive_}]() mutable {
      std::string error = sound::load(file).error;
      post_to_main_context(g_main_context_default(), [error = std::move(error), done = std::move(done), alive] {
        if (!alive.expired() && done) {
          done(error);
        }
      });
    });
  }

  void SoundPlayer::start(const std::filesystem::path& file, sound::Wave wave, Done done) {
    pw_core* core = connect() ? wp_core_get_pw_core(core_) : nullptr;
    if (core == nullptr) {
      kLog.debug("PipeWire is not running; {} is not played", file.string());
      if (done) {
        done(Result::NoOutput);
      }
      return;
    }

    auto stream = std::make_unique<Stream>();
    stream->owner = this;
    stream->file = file;
    stream->wave = std::move(wave);
    stream->done = std::move(done);

    pw_properties* properties = pw_properties_new(
        PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback", PW_KEY_MEDIA_ROLE, "Notification",
        PW_KEY_NODE_NAME, "shelly-sounds", PW_KEY_NODE_DESCRIPTION, "Shelly sounds", PW_KEY_MEDIA_NAME,
        file.filename().c_str(), nullptr
    );
    stream->handle = pw_stream_new(core, "shelly-sounds", properties); // Takes the properties.
    if (stream->handle == nullptr) {
      kLog.warning("cannot make a stream for {}", file.string());
      if (stream->done) {
        stream->done(Result::NoOutput);
      }
      return;
    }
    pw_stream_add_listener(stream->handle, &stream->listener, &Stream::events(), stream.get());

    spa_audio_info_raw info{};
    info.format = spa_format(stream->wave.format);
    info.rate = static_cast<std::uint32_t>(stream->wave.rate);
    info.channels = static_cast<std::uint32_t>(stream->wave.channels);
    set_positions(info);
    std::uint8_t pod[1024];
    spa_pod_builder builder{};
    spa_pod_builder_init(&builder, pod, sizeof(pod));
    const spa_pod* parameters[1] = {spa_format_audio_raw_build(&builder, SPA_PARAM_EnumFormat, &info)};

    Stream* raw = stream.get();
    streams_.push_back(std::move(stream));
    const int connected = pw_stream_connect(
        raw->handle, PW_DIRECTION_OUTPUT, PW_ID_ANY,
        static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS), parameters, 1
    );
    if (connected < 0) {
      kLog.warning("cannot play {}: {}", file.string(), g_strerror(-connected));
      finish(raw, Result::NoOutput);
      return;
    }
    kLog.debug(
        "playing {} ({} ms, {} Hz, {} channel(s))", file.string(), raw->wave.duration_ms(), raw->wave.rate,
        raw->wave.channels
    );
    raw->watchdog = Glib::signal_timeout().connect(
        [this, raw] {
          kLog.warning("nothing took {}; giving it up", raw->file.string());
          raw->watchdog = sigc::connection{}; // This timer ends by returning; finish() need not stop it.
          finish(raw, Result::NoOutput);
          return false;
        },
        static_cast<unsigned>(raw->wave.duration_ms()) + kNoOutputGraceMs
    );
  }

  void SoundPlayer::finish_later(Stream& stream, Result result) {
    if (stream.finishing) {
      return;
    }
    stream.finishing = true;
    Stream* raw = &stream;
    Glib::signal_idle().connect_once([this, raw, result, alive = std::weak_ptr<bool>{alive_}] {
      if (!alive.expired()) {
        finish(raw, result);
      }
    });
  }

  void SoundPlayer::finish(Stream* stream, Result result) {
    const auto found = std::ranges::find_if(streams_, [stream](const std::unique_ptr<Stream>& entry) {
      return entry.get() == stream;
    });
    if (found == streams_.end()) {
      return; // Already ended another way.
    }
    std::unique_ptr<Stream> owned = std::move(*found);
    streams_.erase(found);
    owned->watchdog.disconnect();
    spa_hook_remove(&owned->listener);
    pw_stream_destroy(owned->handle);
    // The destructor ends sounds without telling anyone: their owners are going too.
    if (owned->done && alive_) {
      owned->done(result);
    }
  }

} // namespace shelly::services
