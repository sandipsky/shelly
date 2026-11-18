#pragma once

#include "core/clipboard.hpp"
#include "services/data_control.hpp"
#include "services/virtual_keyboard.hpp"

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>
#include <vector>

using GMainContext = struct _GMainContext;

namespace shelly {
  class SerialWorker;
}

namespace shelly::services {

  // Clipboard history (CLW-01 to CLW-04, ARCH-27; docs/parity/clipboard.md).
  //
  //   - Every selection of the session is read through data-control (one text or image
  //     type, in the reference's order) and, unless a password manager marks it
  //     sensitive, kept in history: duplicates absorbed, pins first, trimmed to the
  //     configured size and to a byte budget.
  //   - History is stored in `directory` (index.json and entries/<id>.bin), directories
  //     0700 and files 0600, unencrypted (CLW-04, D44). All file work runs on a worker.
  //   - With keep_from_closed_apps, the last selection is offered again when the
  //     application that owned it goes away.
  //   - An entry used from the panel becomes the selection again; auto-paste then types a
  //     paste chord into the focused window.
  class ClipboardService {
  public:
    struct Options {
      bool enabled = true; // History is recorded and stored.
      bool keep_from_closed_apps = true;
      std::size_t max_entries = 100;
    };

    // `display` and `seat` are GDK's; null gives an unavailable service.
    ClipboardService(wl_display* display, wl_seat* seat, std::filesystem::path directory);
    ~ClipboardService();
    ClipboardService(const ClipboardService&) = delete;
    ClipboardService& operator=(const ClipboardService&) = delete;

    void set_options(const Options& options);
    [[nodiscard]] const Options& options() const { return options_; }

    // The compositor offers a data-control protocol (ARCH-27).
    [[nodiscard]] bool available() const { return control_.available(); }
    // Why the clipboard widget and panel are unavailable, or nothing (WGT-03).
    [[nodiscard]] std::optional<std::string> unavailable_reason() const;

    [[nodiscard]] const std::vector<clipboard::Entry>& entries() const { return history_.entries(); }

    // The bytes of an entry, from memory or read from disk on the worker. `done` runs on
    // the main loop; null when they cannot be read.
    void load_payload(const std::string& id, std::function<void(std::shared_ptr<const std::string>)> done);
    // Drops payloads that are safely on disk (the panel closed).
    void release_payloads();

    // Makes the entry the selection again; an unpinned one moves to the top first, so its
    // echo is absorbed as a duplicate (docs/parity/clipboard.md). `done(true)` once set.
    void activate(const std::string& id, std::function<void(bool)> done);
    // Text of Shelly's own, such as a calculation (LCH-05). False without data-control.
    bool copy_text(const std::string& text);

    void set_pinned(const std::string& id, bool pinned);
    void remove(const std::string& id);
    void clear(bool keep_pinned);

    // CLW-03: image_action_command on an image entry. {path} is the exported image,
    // {stdin} marks where it is piped in; without {path} the image arrives on stdin.
    void run_image_action(const std::string& id, const std::string& command);

    // Types the paste chord for `mode` (auto, ctrl_v, ctrl_shift_v, shift_insert) after
    // `delay_ms`, for an image or text entry. Off does nothing.
    void paste_later(const std::string& mode, bool image, unsigned int delay_ms);

    // entries() changed.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }
    // available() changed.
    [[nodiscard]] sigc::signal<void()>& signal_availability() { return signal_availability_; }

  private:
    struct Capture {
      std::vector<std::string> mime_types;
      std::string data_mime;
      std::shared_ptr<const std::string> data;
      std::string sha256;
      std::int64_t time_ms = 0;
    };

    void on_selection(const std::optional<DataControl::Offer>& offer);
    void on_read(
        std::uint64_t serial, const std::vector<std::string>& offered, const std::string& mime,
        std::optional<std::string> data
    );
    void apply_capture(Capture capture);
    void adopt_backup();
    void save();
    void changed();

    DataControl control_;
    VirtualKeyboard keyboard_;
    std::filesystem::path directory_;
    Options options_;
    clipboard::History history_;
    bool loaded_ = false;
    std::vector<Capture> held_; // Captures that arrived before the stored history loaded.
    // Payloads not yet on disk, and payloads read back for the panel.
    std::map<std::string, std::shared_ptr<const std::string>> unsaved_;
    std::map<std::string, std::shared_ptr<const std::string>> cache_;
    std::uint64_t counter_ = 0;
    std::uint64_t current_serial_ = 0;
    // The last selection, kept to be offered again after its owner exits.
    std::string backup_mime_;
    std::shared_ptr<const std::string> backup_;
    sigc::connection adoption_;
    sigc::connection paste_timer_;
    GMainContext* context_;
    std::shared_ptr<bool> alive_;
    std::unique_ptr<SerialWorker> worker_;
    sigc::signal<void()> signal_changed_;
    sigc::signal<void()> signal_availability_;
  };

} // namespace shelly::services
