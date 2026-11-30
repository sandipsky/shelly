#include "services/wireplumber.hpp"

#include <wp/wp.h>

namespace shelly::services {

  void ensure_wireplumber() {
    static const bool done = [] {
      wp_init(static_cast<WpInitFlags>(WP_INIT_PIPEWIRE | WP_INIT_SPA_TYPES));
      return true;
    }();
    (void)done;
  }

} // namespace shelly::services
