#pragma once

namespace shelly::services {

  // Initialises WirePlumber and PipeWire underneath, once for the process, however many
  // services connect (the audio service, the sound player).
  void ensure_wireplumber();

} // namespace shelly::services
