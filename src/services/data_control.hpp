#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <sigc++/signal.h>
#include <string>
#include <vector>

struct wl_display;
struct wl_seat;

namespace shelly::services {

  // The clipboard of the whole session, through a data-control protocol (ARCH-27): the
  // GDK clipboard sees the selection only while a Shelly surface has focus.
  //
  //   - ext-data-control-v1 when the compositor offers it, else wlr-data-control
  //     (zwlr_data_control_manager_v1); bound on GDK's connection, events on the main
  //     loop (ARCH-21). Without either, available() stays false.
  //   - Every new selection is announced with the MIME types it is offered in; its data
  //     is read through a pipe, without blocking, up to a size limit (NFR-01).
  //   - Shelly can become the selection's owner, serving its bytes to whoever pastes.
  class DataControl {
  public:
    // One selection the compositor announced. Valid until the next one replaces it.
    struct Offer {
      std::uint64_t serial = 0; // Increases with every selection.
      std::vector<std::string> mime_types;
      bool own = false; // Shelly itself set this selection.
    };

    // `display` and `seat` are GDK's; null gives an unavailable instance.
    DataControl(wl_display* display, wl_seat* seat);
    ~DataControl();
    DataControl(const DataControl&) = delete;
    DataControl& operator=(const DataControl&) = delete;

    [[nodiscard]] bool available() const;

    // Reads the selection `serial` as `mime_type`. `done` runs on the main loop with the
    // bytes, or with nothing when that selection is no longer the current one, the read
    // failed, took longer than `timeout_ms`, or grew past `max_bytes`. It never runs
    // after the DataControl is destroyed.
    void read(
        std::uint64_t serial, const std::string& mime_type, std::size_t max_bytes, unsigned int timeout_ms,
        std::function<void(std::optional<std::string>)> done
    );

    // Makes Shelly the owner of the selection, offering `data` under each of
    // `mime_types`. Returns false when the protocol is missing.
    bool set_selection(std::vector<std::string> mime_types, std::string data);

    // A new selection, or nullopt when the selection was cleared.
    [[nodiscard]] sigc::signal<void(const std::optional<Offer>&)>& signal_selection() { return signal_selection_; }
    // available() changed.
    [[nodiscard]] sigc::signal<void()>& signal_availability() { return signal_availability_; }

    class Impl;

  private:
    std::unique_ptr<Impl> impl_;
    sigc::signal<void(const std::optional<Offer>&)> signal_selection_;
    sigc::signal<void()> signal_availability_;
  };

} // namespace shelly::services
