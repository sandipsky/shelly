#include "services/lock_keys_service.hpp"

#include "core/main_context.hpp"
#include "core/private_file.hpp"
#include "core/serial_worker.hpp"

#include <glib.h>
#include <glibmm/main.h>

namespace shelly::services {

  namespace {

    namespace fs = std::filesystem;

    // NFR-02: no polling faster than once a second.
    constexpr unsigned int kPollSeconds = 1;

    // "input3::capslock" names the LED by what follows the last "::".
    bool lit(const fs::path& led) {
      const std::optional<std::string> text = private_file::read(led / "brightness", 64);
      return text && !text->empty() && text->front() != '0';
    }

  } // namespace

  LockKeysService::LockKeysService(std::filesystem::path root)
      : root_(std::move(root)), context_(g_main_context_default()), alive_(std::make_shared<bool>(true)),
        worker_(std::make_unique<SerialWorker>()) {}

  LockKeysService::~LockKeysService() { timer_.disconnect(); }

  std::optional<osd::LockState> LockKeysService::read(const std::filesystem::path& root) {
    std::error_code error;
    const fs::path leds = root / "class" / "leds";
    osd::LockState state;
    bool any = false;
    for (const fs::directory_entry& item : fs::directory_iterator(leds, error)) {
      const std::string name = item.path().filename().string();
      const std::size_t colons = name.rfind("::");
      if (colons == std::string::npos) {
        continue;
      }
      const std::string_view function = std::string_view{name}.substr(colons + 2);
      bool* key = function == "capslock" ? &state.caps
          : function == "numlock"        ? &state.num
          : function == "scrolllock"     ? &state.scroll
                                         : nullptr;
      if (key == nullptr) {
        continue;
      }
      any = true;
      *key = *key || lit(item.path());
    }
    return any ? std::optional<osd::LockState>{state} : std::nullopt;
  }

  void LockKeysService::set_active(bool active) {
    if (active == active_) {
      return;
    }
    active_ = active;
    timer_.disconnect();
    if (!active_) {
      available_ = false;
      return;
    }
    poll();
    timer_ = Glib::signal_timeout().connect_seconds(
        [this] {
          poll();
          return true;
        },
        kPollSeconds
    );
  }

  void LockKeysService::poll() {
    if (busy_) {
      return;
    }
    busy_ = true;
    worker_->post([alive = std::weak_ptr<bool>{alive_}, context = context_, root = root_, this] {
      std::optional<osd::LockState> state = read(root);
      post_to_main_context(context, [alive, state, this] {
        if (alive.expired()) {
          return;
        }
        busy_ = false;
        if (!active_) {
          return;
        }
        const bool was_available = available_;
        available_ = state.has_value();
        if (state && (*state != state_ || !was_available)) {
          state_ = *state;
          signal_changed_.emit();
        }
      });
    });
  }

} // namespace shelly::services
