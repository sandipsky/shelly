// Ported from Noctalia v5.5.0, src/shell/wayland/clipboard_service.cpp (capture, history,
// re-offering, image action) and src/shell/clipboard/clipboard_paste.cpp (auto-paste).
// Copyright (c) 2026 noctalia-dev. MIT licence; see THIRD_PARTY_NOTICES.md.

#include "services/clipboard_service.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/private_file.hpp"
#include "core/serial_worker.hpp"

#include <chrono>
#include <glib.h>
#include <glibmm/main.h>
#include <set>
#include <sys/stat.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"clipboard"};

    // The reference waits for a selection without a limit; a source that never closes its
    // end would hold the pipe until the next copy. Shelly gives up after this.
    constexpr unsigned int kReadTimeoutMs = 30000;

    constexpr const char* kManifest = "index.json";
    constexpr const char* kBrokenManifest = "index.json.broken";

    std::int64_t now_ms() {
      return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
          .count();
    }

    std::string sha256(std::string_view data) {
      gchar* hex = g_compute_checksum_for_data(
          G_CHECKSUM_SHA256, reinterpret_cast<const guchar*>(data.data()), static_cast<gsize>(data.size())
      );
      std::string result = hex != nullptr ? std::string{hex} : std::string{};
      g_free(hex);
      return result;
    }

    // The reference's extension table, for exports.
    std::string extension_for(std::string_view mime) {
      struct Pair {
        std::string_view mime;
        std::string_view extension;
      };
      constexpr Pair kExtensions[] = {
          {"image/png", ".png"},   {"image/jpeg", ".jpg"},  {"image/jxl", ".jxl"},     {"image/avif", ".avif"},
          {"image/heic", ".heic"}, {"image/heif", ".heif"}, {"image/webp", ".webp"},   {"image/gif", ".gif"},
          {"image/bmp", ".bmp"},   {"image/tiff", ".tiff"}, {"image/svg+xml", ".svg"},
      };
      for (const Pair& pair : kExtensions) {
        if (pair.mime == mime) {
          return std::string{pair.extension};
        }
      }
      return ".img";
    }

    std::filesystem::path payload_file(const std::filesystem::path& directory, const std::string& id) {
      return directory / "entries" / (id + ".bin");
    }

    // Runs on the worker: removes the exports of `ids`, or every export when `ids` is null.
    void delete_exports(const std::filesystem::path& directory, const std::set<std::string>* ids) {
      std::error_code error;
      for (const auto& file : std::filesystem::directory_iterator(directory / "exports", error)) {
        if (ids == nullptr || ids->contains(file.path().stem().string())) {
          std::filesystem::remove(file.path(), error);
        }
      }
    }

  } // namespace

  ClipboardService::ClipboardService(wl_display* display, wl_seat* seat, std::filesystem::path directory)
      : control_(display, seat), keyboard_(display, seat), directory_(std::move(directory)),
        context_(g_main_context_ref_thread_default()), alive_(std::make_shared<bool>(true)),
        worker_(std::make_unique<SerialWorker>()) {
    control_.signal_selection().connect([this](const std::optional<DataControl::Offer>& offer) {
      on_selection(offer);
    });
    control_.signal_availability().connect([this] { signal_availability_.emit(); });

    // The stored history, read and checked on the worker. Exports from an earlier run go.
    worker_->post([directory = directory_, context = context_, alive = std::weak_ptr<bool>{alive_}, this] {
      auto loaded = std::make_shared<std::vector<clipboard::Entry>>();
      private_file::ensure_directory(directory);
      private_file::ensure_directory(directory / "entries");
      delete_exports(directory, nullptr);
      const std::filesystem::path manifest = directory / kManifest;
      if (std::optional<std::string> text = private_file::read(manifest, clipboard::kMaxManifestBytes)) {
        if (std::optional<std::vector<clipboard::Entry>> entries = clipboard::parse_manifest(*text)) {
          for (clipboard::Entry& entry : *entries) {
            const std::filesystem::path file = payload_file(directory, entry.id);
            std::error_code error;
            // A payload counts only when its size is the one recorded.
            if (std::filesystem::file_size(file, error) != entry.size || error) {
              continue;
            }
            ::chmod(file.c_str(), S_IRUSR | S_IWUSR);
            if (entry.sha256.empty()) {
              if (const std::optional<std::string> data = private_file::read(file, entry.size)) {
                entry.sha256 = sha256(*data);
              }
            }
            loaded->push_back(std::move(entry));
          }
          ::chmod(manifest.c_str(), S_IRUSR | S_IWUSR);
        } else {
          // Kept aside once, so the user can look at it; history starts empty.
          std::error_code error;
          std::filesystem::rename(manifest, directory / kBrokenManifest, error);
          kLog.warning("{} could not be read; history starts empty", manifest.string());
        }
      }
      post_to_main_context(context, [this, alive, loaded] {
        if (alive.expired()) {
          return;
        }
        loaded_ = true;
        if (options_.enabled) {
          history_.merge_loaded(std::move(*loaded));
        }
        // Captures that arrived meanwhile, with the normal duplicate rule (point 14).
        std::vector<Capture> held = std::move(held_);
        held_.clear();
        for (Capture& capture : held) {
          apply_capture(std::move(capture));
        }
        static_cast<void>(history_.take_removed()); // Trimmed on load: the next save sweeps them.
        changed();
      });
    });
  }

  ClipboardService::~ClipboardService() {
    adoption_.disconnect();
    paste_timer_.disconnect();
    worker_.reset(); // Writes already queued still land.
    alive_.reset();
    g_main_context_unref(context_);
  }

  void ClipboardService::changed() { signal_changed_.emit(); }

  std::optional<std::string> ClipboardService::unavailable_reason() const {
    if (!options_.enabled) {
      return std::string{"Clipboard history is off"};
    }
    if (!available()) {
      return std::string{"Your compositor does not offer clipboard access (data-control)"};
    }
    return std::nullopt;
  }

  void ClipboardService::set_options(const Options& options) {
    const bool was_enabled = options_.enabled;
    options_ = options;
    if (!options_.keep_from_closed_apps) {
      backup_.reset();
      backup_mime_.clear();
    }
    if (was_enabled && !options_.enabled) {
      // Off: nothing recorded or written; the files stay for when it comes back on.
      history_.reset({});
      static_cast<void>(history_.take_removed());
      unsaved_.clear();
      cache_.clear();
      changed();
      return;
    }
    if (!was_enabled && options_.enabled && loaded_) {
      // Back on: the stored history returns.
      worker_->post([directory = directory_, context = context_, alive = std::weak_ptr<bool>{alive_}, this] {
        auto loaded = std::make_shared<std::vector<clipboard::Entry>>();
        if (std::optional<std::string> text = private_file::read(directory / kManifest, clipboard::kMaxManifestBytes)) {
          if (std::optional<std::vector<clipboard::Entry>> entries = clipboard::parse_manifest(*text)) {
            *loaded = std::move(*entries);
          }
        }
        post_to_main_context(context, [this, alive, loaded] {
          if (!alive.expired() && options_.enabled) {
            history_.merge_loaded(std::move(*loaded));
            static_cast<void>(history_.take_removed());
            changed();
          }
        });
      });
    }
    const std::size_t before = history_.entries().size();
    history_.set_max_entries(options_.max_entries);
    if (history_.entries().size() != before) {
      save(); // Lowering the limit trims at once.
    }
    changed();
  }

  // ---- Capture ------------------------------------------------------------------------------

  void ClipboardService::on_selection(const std::optional<DataControl::Offer>& offer) {
    adoption_.disconnect();
    if (!offer) {
      // The owner went away (or cleared it). Offered again on the next turn of the main
      // loop, so a replacement in the same batch of events wins.
      if (options_.keep_from_closed_apps && backup_) {
        adoption_ = Glib::signal_idle().connect([this] {
          adopt_backup();
          return false;
        });
      }
      return;
    }
    current_serial_ = offer->serial;
    // A new selection replaces what was kept of the last one.
    backup_.reset();
    backup_mime_.clear();
    // CLW-04: a secret is never read, kept or offered again.
    if (clipboard::is_sensitive(offer->mime_types)) {
      kLog.debug("a sensitive selection is not kept");
      return;
    }
    const std::optional<std::string> mime = clipboard::choose_mime(offer->mime_types);
    if (!mime) {
      return;
    }
    const bool text = clipboard::is_text_mime(*mime);
    const std::size_t ceiling = options_.keep_from_closed_apps ? clipboard::kMaxKeptBytes
        : text                                                 ? clipboard::kMaxTextBytes
                                                               : clipboard::kMaxImageBytes;
    control_.read(
        offer->serial, *mime, ceiling, kReadTimeoutMs,
        [this, alive = std::weak_ptr<bool>{alive_}, serial = offer->serial, offered = offer->mime_types,
         chosen = *mime](std::optional<std::string> data) {
          if (!alive.expired()) {
            on_read(serial, offered, chosen, std::move(data));
          }
        }
    );
  }

  void ClipboardService::on_read(
      std::uint64_t serial, const std::vector<std::string>& offered, const std::string& mime,
      std::optional<std::string> data
  ) {
    if (!data || data->empty() || serial != current_serial_) {
      return;
    }
    auto bytes = std::make_shared<const std::string>(std::move(*data));
    if (options_.keep_from_closed_apps && bytes->size() <= clipboard::kMaxKeptBytes) {
      backup_mime_ = mime;
      backup_ = bytes;
    }
    const bool text = clipboard::is_text_mime(mime);
    if (bytes->size() > (text ? clipboard::kMaxTextBytes : clipboard::kMaxImageBytes)) {
      return;
    }
    if (text && clipboard::is_blank_text(*bytes)) {
      return;
    }
    if (!options_.enabled) {
      return;
    }
    Capture capture{offered, mime, bytes, {}, now_ms()};
    // The checksum of a large image takes a moment: on the worker (NFR-01).
    worker_->post([capture = std::move(capture), context = context_, alive = std::weak_ptr<bool>{alive_},
                   this]() mutable {
      capture.sha256 = sha256(*capture.data);
      post_to_main_context(context, [this, alive, capture = std::move(capture)]() mutable {
        if (alive.expired() || !options_.enabled) {
          return;
        }
        if (!loaded_) {
          held_.push_back(std::move(capture));
          return;
        }
        apply_capture(std::move(capture));
      });
    });
  }

  void ClipboardService::apply_capture(Capture capture) {
    clipboard::Entry entry;
    entry.id = clipboard::make_id(capture.time_ms, ++counter_);
    entry.mime_types = std::move(capture.mime_types);
    if (std::ranges::find(entry.mime_types, capture.data_mime) == entry.mime_types.end()) {
      entry.mime_types.push_back(capture.data_mime);
    }
    entry.data_mime = capture.data_mime;
    if (clipboard::is_text_mime(entry.data_mime)) {
      entry.preview = clipboard::text_preview(*capture.data);
    }
    entry.size = capture.data->size();
    entry.captured_ms = capture.time_ms;
    entry.sha256 = std::move(capture.sha256);
    const std::string id = entry.id;
    if (history_.add(std::move(entry)) == clipboard::History::Added::Duplicate) {
      return;
    }
    unsaved_[id] = capture.data;
    save();
    changed();
  }

  void ClipboardService::adopt_backup() {
    if (!options_.keep_from_closed_apps || !backup_) {
      return;
    }
    // An image cut short by its owner dying is not offered again.
    if (!clipboard::payload_looks_complete(backup_mime_, *backup_)) {
      kLog.debug("the last selection was cut short; not offered again");
      return;
    }
    kLog.debug("offering the last selection again after its owner went away");
    control_.set_selection(clipboard::offer_types(backup_mime_), *backup_);
  }

  // ---- Storage ------------------------------------------------------------------------------

  void ClipboardService::save() {
    // Never before the stored history has loaded: the sweep below would delete it.
    if (!options_.enabled || !loaded_) {
      return;
    }
    std::vector<std::string> removed = history_.take_removed();
    for (const std::string& id : removed) {
      unsaved_.erase(id);
      cache_.erase(id);
    }
    std::vector<std::pair<std::string, std::shared_ptr<const std::string>>> payloads;
    std::set<std::string> named;
    for (const clipboard::Entry& entry : history_.entries()) {
      named.insert(entry.id);
      if (const auto found = unsaved_.find(entry.id); found != unsaved_.end()) {
        payloads.emplace_back(entry.id, found->second);
      }
    }
    worker_->post([directory = directory_, manifest = clipboard::to_manifest(history_.entries()), payloads,
                   named = std::move(named), removed = std::set<std::string>(removed.begin(), removed.end()),
                   context = context_, alive = std::weak_ptr<bool>{alive_}, this] {
      std::vector<std::string> written;
      for (const auto& [id, data] : payloads) {
        if (private_file::write(payload_file(directory, id), *data)) {
          written.push_back(id);
        }
      }
      private_file::write(directory / kManifest, manifest);
      // Payload files the manifest no longer names go, and their exports.
      std::error_code error;
      for (const auto& file : std::filesystem::directory_iterator(directory / "entries", error)) {
        if (!named.contains(file.path().stem().string())) {
          std::filesystem::remove(file.path(), error);
        }
      }
      delete_exports(directory, &removed);
      post_to_main_context(context, [this, alive, payloads, written] {
        if (alive.expired()) {
          return;
        }
        // On disk now: the bytes leave memory, unless the panel still shows them.
        for (const auto& [id, data] : payloads) {
          if (std::ranges::find(written, id) == written.end()) {
            continue;
          }
          const auto found = unsaved_.find(id);
          if (found != unsaved_.end() && found->second == data) {
            unsaved_.erase(found);
          }
        }
      });
    });
  }

  void
  ClipboardService::load_payload(const std::string& id, std::function<void(std::shared_ptr<const std::string>)> done) {
    if (const auto found = unsaved_.find(id); found != unsaved_.end()) {
      done(found->second);
      return;
    }
    if (const auto found = cache_.find(id); found != cache_.end()) {
      done(found->second);
      return;
    }
    const clipboard::Entry* entry = history_.find(id);
    if (entry == nullptr) {
      done(nullptr);
      return;
    }
    worker_->post([file = payload_file(directory_, id), size = entry->size, id, done = std::move(done),
                   context = context_, alive = std::weak_ptr<bool>{alive_}, this]() mutable {
      std::optional<std::string> data = private_file::read(file, size);
      auto bytes = data && data->size() == size ? std::make_shared<const std::string>(std::move(*data)) : nullptr;
      post_to_main_context(context, [this, alive, id, bytes, done = std::move(done)] {
        if (alive.expired()) {
          return;
        }
        if (bytes && history_.find(id) != nullptr) {
          cache_[id] = bytes;
        }
        done(bytes);
      });
    });
  }

  void ClipboardService::release_payloads() { cache_.clear(); }

  // ---- Actions ------------------------------------------------------------------------------

  void ClipboardService::activate(const std::string& id, std::function<void(bool)> done) {
    load_payload(id, [this, id, done = std::move(done)](std::shared_ptr<const std::string> data) {
      const clipboard::Entry* entry = history_.find(id);
      if (!data || entry == nullptr) {
        done(false);
        return;
      }
      const std::string mime = entry->data_mime;
      // Promoted before the selection is set, so its echo is the newest unpinned entry
      // and is absorbed as a duplicate.
      if (!entry->pinned) {
        history_.promote(id, now_ms());
        save();
        changed();
      }
      done(control_.set_selection(clipboard::offer_types(mime), *data));
    });
  }

  bool ClipboardService::copy_text(const std::string& text) {
    return control_.set_selection(clipboard::offer_types("text/plain;charset=utf-8"), text);
  }

  void ClipboardService::set_pinned(const std::string& id, bool pinned) {
    history_.set_pinned(id, pinned);
    save();
    changed();
  }

  void ClipboardService::remove(const std::string& id) {
    history_.remove(id);
    save();
    changed();
  }

  void ClipboardService::clear(bool keep_pinned) {
    history_.clear(keep_pinned);
    save();
    changed();
  }

  void ClipboardService::run_image_action(const std::string& id, const std::string& command) {
    const clipboard::Entry* entry = history_.find(id);
    if (entry == nullptr || entry->is_text() || command.empty()) {
      return;
    }
    const std::string mime = entry->data_mime;
    load_payload(id, [this, id, mime, command](std::shared_ptr<const std::string> data) {
      if (!data) {
        return;
      }
      worker_->post([file = directory_ / "exports" / (id + extension_for(mime)), data, command] {
        if (!private_file::write(file, *data)) {
          return;
        }
        // The reference's rules: {path} is the quoted path, {stdin} becomes "-", and
        // without {path} (or with {stdin}) the image is piped in.
        gchar* quoted = g_shell_quote(file.c_str());
        const std::string path = quoted;
        g_free(quoted);
        std::string line = command;
        const bool has_path = line.find("{path}") != std::string::npos;
        const bool has_stdin = line.find("{stdin}") != std::string::npos;
        for (std::size_t at = 0; (at = line.find("{path}", at)) != std::string::npos; at += path.size()) {
          line.replace(at, 6, path);
        }
        for (std::size_t at = 0; (at = line.find("{stdin}", at)) != std::string::npos; ++at) {
          line.replace(at, 7, "-");
        }
        if (!has_path || has_stdin) {
          line = "cat -- " + path + " | " + line;
        }
        const char* argv[] = {"/bin/sh", "-lc", line.c_str(), nullptr};
        GError* error = nullptr;
        if (g_spawn_async(
                nullptr, const_cast<char**>(argv), nullptr, G_SPAWN_DEFAULT, nullptr, nullptr, nullptr, &error
            )
            == 0) {
          kLog.warning("cannot run the image action: {}", error != nullptr ? error->message : "unknown error");
          g_clear_error(&error);
        }
      });
    });
  }

  void ClipboardService::paste_later(const std::string& mode, bool image, unsigned int delay_ms) {
    std::optional<PasteChord> chord;
    if (mode == "auto") {
      chord = image ? PasteChord::CtrlV : PasteChord::CtrlShiftV;
    } else if (mode == "ctrl_v") {
      chord = PasteChord::CtrlV;
    } else if (mode == "ctrl_shift_v") {
      chord = PasteChord::CtrlShiftV;
    } else if (mode == "shift_insert") {
      chord = PasteChord::ShiftInsert;
    }
    if (!chord) {
      return;
    }
    paste_timer_.disconnect();
    paste_timer_ = Glib::signal_timeout().connect(
        [this, chord = *chord] {
          if (!keyboard_.type(chord)) {
            kLog.warning_once(
                "auto-paste", "auto-paste needs a virtual keyboard, which this compositor does not offer"
            );
          }
          return false;
        },
        delay_ms
    );
  }

} // namespace shelly::services
