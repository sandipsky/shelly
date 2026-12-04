#pragma once

#include <optional>
#include <string>

namespace shelly::services {

  // Usage and temperature of an NVIDIA card under NVIDIA's own driver, which keeps
  // neither in sysfs (GPU-11). They come from the driver's management library,
  // libnvidia-ml.so.1, loaded at run time when such a card is read and never linked: a
  // machine without it simply has no figures for the card (NFR-04).
  //
  // Every call may block for tens of milliseconds and wakes a sleeping card, so this
  // lives on the system monitor's worker thread and is opened only for a card that is
  // awake (GPU-12). An open session can keep a card from powering down; close() ends it.
  class Nvml {
  public:
    struct Reading {
      std::optional<double> usage;       // Percent of the last sample period the GPU was busy.
      std::optional<double> temperature; // Degrees Celsius.
    };

    Nvml() = default;
    ~Nvml();
    Nvml(const Nvml&) = delete;
    Nvml& operator=(const Nvml&) = delete;

    // Starts a session with the card at PCI address `address` ("0000:01:00.0"). False
    // when the library is missing, does not match the driver, or does not know the card.
    bool open(const std::string& address);
    [[nodiscard]] bool is_open() const { return device_ != nullptr; }
    void close();

    // Nothing when the session is not open or the card answers neither question.
    [[nodiscard]] std::optional<Reading> read();

  private:
    struct Library;

    Library* library_ = nullptr; // Loaded once and kept: unloading a vendor library is not worth the risk.
    bool initialized_ = false;
    void* device_ = nullptr;
  };

} // namespace shelly::services
