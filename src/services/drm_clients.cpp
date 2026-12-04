#include "services/drm_clients.hpp"

#include "services/sysmon_probe.hpp"

#include <algorithm>
#include <system_error>

namespace shelly::services {

  namespace {

    namespace fs = std::filesystem;

    bool all_digits(const std::string& text) {
      return !text.empty() && std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; });
    }

    // Whether the descriptor at `link` is one of the card's device files, now.
    bool points_at(const fs::path& link, const std::vector<std::string>& nodes) {
      std::error_code gone;
      const fs::path target = fs::read_symlink(link, gone);
      return !gone && std::ranges::find(nodes, target.native()) != nodes.end();
    }

  } // namespace

  DrmClients::DrmClients(fs::path proc) : proc_(std::move(proc)) {}

  void DrmClients::reset() {
    descriptors_.clear();
    samples_since_walk_ = kWalkEvery;
  }

  void DrmClients::walk(const std::vector<std::string>& nodes) {
    descriptors_.clear();
    const fs::directory_iterator end;
    std::error_code error;
    for (fs::directory_iterator process(proc_, error); !error && process != end; process.increment(error)) {
      const std::string pid = process->path().filename().string();
      if (!all_digits(pid)) {
        continue;
      }
      // Another user's process cannot be listed: skipped, not reported.
      std::error_code denied;
      for (fs::directory_iterator fd(process->path() / "fd", denied); !denied && fd != end; fd.increment(denied)) {
        if (points_at(fd->path(), nodes)) {
          descriptors_.push_back({pid, fd->path().filename().string()});
        }
      }
    }
  }

  gpu::EngineSample DrmClients::sample(const std::vector<std::string>& nodes, std::int64_t now_ms) {
    if (samples_since_walk_ >= kWalkEvery) {
      walk(nodes);
      samples_since_walk_ = 0;
    }
    ++samples_since_walk_;

    gpu::EngineSample sample;
    sample.at_ms = now_ms;
    bool any_engine = false;
    std::erase_if(descriptors_, [&](const Descriptor& descriptor) {
      // Since the walk the program may have closed it, and the number may be another file's.
      const fs::path process = proc_ / descriptor.pid;
      if (!points_at(process / "fd" / descriptor.fd, nodes)) {
        return true;
      }
      const std::optional<std::string> text = sysmon_probe::read_text(process / "fdinfo" / descriptor.fd);
      if (!text) {
        return true;
      }
      if (std::optional<gpu::Client> client = gpu::parse_fdinfo(*text)) {
        any_engine = any_engine || !client->engines.empty();
        // A descriptor shared between processes is one client: counted once.
        sample.clients.insert_or_assign(client->id, std::move(client->engines));
      }
      return false;
    });
    sample.told = descriptors_.empty() || any_engine;
    return sample;
  }

} // namespace shelly::services
