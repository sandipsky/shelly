// shelly-settings: the Settings app (ARCH-02, SET-01). A separate process, so a crash
// here can never take down the bar or the lock screen.

#include "settings/settings_application.hpp"
#include "ui/components/stylesheet.hpp"

int main(int argc, char** argv) {
  shelly::ui::prepare_environment();
  const auto application = shelly::settings::SettingsApplication::create();
  return application->run(argc, argv);
}
