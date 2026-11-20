#pragma once

#include "services/weather_service.hpp"
#include "ui/bar/bar_widget.hpp"
#include "ui/components/icon.hpp"

#include <gtkmm/label.h>
#include <memory>

namespace shelly::ui::bar {

  // The Weather widget (WX-01 to WX-05; docs/parity/weather.md): a condition glyph and
  // the temperature at the chosen place.
  //
  //   - Without a place it takes no space (WGT-03); it fetches only while shown (NFR-02).
  //   - The temperature is as wide as its value; nothing is reserved (D252).
  //   - The tooltip names the place, then the reference's rows; when the data is not
  //     fresh it says when it was fetched (WX-05).
  //   - No gestures (DS-44).
  class WeatherWidget final : public BarWidget {
  public:
    explicit WeatherWidget(const Context& context);

  private:
    void sync_watch();
    void refresh();

    services::WeatherService& weather_;
    Icon icon_;
    Gtk::Label temperature_;
    std::unique_ptr<services::WeatherService::Watch> watch_;
  };

} // namespace shelly::ui::bar
