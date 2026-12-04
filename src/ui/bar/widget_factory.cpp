#include "ui/bar/widget_factory.hpp"

#include "ui/widgets/active_window/active_window_widget.hpp"
#include "ui/widgets/audio/audio_widget.hpp"
#include "ui/widgets/battery/battery_widget.hpp"
#include "ui/widgets/bluetooth/bluetooth_widget.hpp"
#include "ui/widgets/clipboard/clipboard_widget.hpp"
#include "ui/widgets/clock/clock_widget.hpp"
#include "ui/widgets/launcher/launcher_widget.hpp"
#include "ui/widgets/network/network_widget.hpp"
#include "ui/widgets/notifications/notifications_widget.hpp"
#include "ui/widgets/session/session_widget.hpp"
#include "ui/widgets/sysmon/sysmon_widget.hpp"
#include "ui/widgets/wallpaper/wallpaper_widget.hpp"
#include "ui/widgets/weather/weather_widget.hpp"
#include "ui/widgets/workspaces/workspaces_widget.hpp"

namespace shelly::ui::bar {

  std::unique_ptr<BarWidget> create_widget(std::string_view id, const Context& context) {
    // M1: Workspaces, Active window and Clock. M3: the status widgets. M4: Launcher,
    // Clipboard and Session. M5: Notifications. M6: Wallpaper. After M9: GPU and Disk.
    if (id == "workspaces") {
      return std::make_unique<WorkspacesWidget>(context);
    }
    if (id == "active_window") {
      return std::make_unique<ActiveWindowWidget>(context);
    }
    if (id == "clock") {
      return std::make_unique<ClockWidget>(context);
    }
    if (id == "audio") {
      return std::make_unique<AudioWidget>(context);
    }
    if (id == "battery") {
      return std::make_unique<BatteryWidget>(context);
    }
    if (id == "network") {
      return std::make_unique<NetworkWidget>(context);
    }
    if (id == "bluetooth") {
      return std::make_unique<BluetoothWidget>(context);
    }
    if (id == "weather") {
      return std::make_unique<WeatherWidget>(context);
    }
    if (id == "launcher") {
      return std::make_unique<LauncherWidget>(context);
    }
    if (id == "clipboard") {
      return std::make_unique<ClipboardWidget>(context);
    }
    if (id == "notifications") {
      return std::make_unique<NotificationsWidget>(context);
    }
    if (id == "session") {
      return std::make_unique<SessionWidget>(context);
    }
    if (id == "wallpaper") {
      return std::make_unique<WallpaperWidget>(context);
    }
    if (id == "cpu") {
      return std::make_unique<SysmonWidget>(context, services::SystemMonitor::Metric::Cpu);
    }
    if (id == "ram") {
      return std::make_unique<SysmonWidget>(context, services::SystemMonitor::Metric::Memory);
    }
    if (id == "gpu") {
      return std::make_unique<SysmonWidget>(context, services::SystemMonitor::Metric::Gpu);
    }
    if (id == "disk") {
      return std::make_unique<SysmonWidget>(context, services::SystemMonitor::Metric::Disk);
    }
    return nullptr;
  }

} // namespace shelly::ui::bar
