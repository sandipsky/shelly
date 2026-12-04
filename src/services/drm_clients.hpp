#pragma once

#include "core/gpu.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace shelly::services {

  // The programs that have a graphics card open, and the engine time each has run up
  // (GPU-11): what /proc/<pid>/fdinfo/<fd> says of every descriptor that points at one of
  // the card's device files. Only this user's programs can be read, which on a desktop
  // is nearly all of them; the compositor is one.
  //
  // Walking every descriptor of every process takes milliseconds, so it is done every
  // few samples only; in between, the descriptors found then are read again. For the
  // system monitor's worker thread (NFR-01).
  class DrmClients {
  public:
    // /proc, except in tests.
    explicit DrmClients(std::filesystem::path proc = "/proc");

    // The engine time of every client of the card with these device files
    // ("/dev/dri/card1", "/dev/dri/renderD128"), now.
    [[nodiscard]] gpu::EngineSample sample(const std::vector<std::string>& nodes, std::int64_t now_ms);

    // Forget the descriptors found: the next sample walks /proc again.
    void reset();

    // A full walk at every this-many-th sample: a program started in between is counted
    // from then on.
    static constexpr int kWalkEvery = 5;

  private:
    struct Descriptor {
      std::string pid;
      std::string fd;
    };

    void walk(const std::vector<std::string>& nodes);

    std::filesystem::path proc_;
    std::vector<Descriptor> descriptors_; // Each one that pointed at the card at the last walk.
    int samples_since_walk_ = kWalkEvery;
  };

} // namespace shelly::services
