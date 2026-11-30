#pragma once

#include "core/sound.hpp"

#include <sigc++/connection.h>
#include <sigc++/signal.h>

struct udev;
struct udev_device;
struct udev_monitor;

namespace shelly::services {

  // USB devices being plugged in and pulled out, for their sounds (§6.11, SND-15). udev's
  // events for the kernel's `usb_device`s go through sound::UsbGate, which decides what is
  // heard; this service reads them.
  //
  // Nothing is watched until set_active(true): the sounds may be off (NFR-02). Without
  // udev there are no events, which is logged once (NFR-04).
  class UsbService {
  public:
    UsbService() = default;
    ~UsbService();
    UsbService(const UsbService&) = delete;
    UsbService& operator=(const UsbService&) = delete;

    // Starts or stops watching. Devices that are there when watching starts are silent.
    void set_active(bool active);

    // The machine goes to sleep, or is back: devices that drop off and return with it
    // are not heard.
    void set_sleeping(bool asleep);
    // The machine is shutting down, or after all is not.
    void set_silent(bool silent) { gate_.silence(silent); }

    // A device was plugged in (true) or pulled out (false), and it is to be heard.
    [[nodiscard]] sigc::signal<void(bool)>& signal_plug() { return signal_plug_; }

  private:
    bool on_monitor();

    udev* udev_ = nullptr;
    udev_monitor* monitor_ = nullptr;
    sigc::connection monitor_source_;
    sound::UsbGate gate_;
    sigc::signal<void(bool)> signal_plug_;
  };

} // namespace shelly::services
