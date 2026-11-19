#pragma once

#include "settings/context.hpp"
#include "ui/components/button.hpp"
#include "ui/components/row.hpp"

#include <sigc++/connection.h>
#include <vector>

namespace shelly::settings {

  // NL-11: the head of the Night Light page's Schedule group while it follows the sun
  // (docs/parity/nightlight.md, point 3). With a place it says when the sun rises and sets
  // there today, as night light computes it; without one it says there is nothing to
  // follow and offers to choose a place on the Weather sub-page, where the location is set
  // (WX-01). Hidden while custom times are chosen.
  class NightLightScheduleRow : public ui::Row {
  public:
    explicit NightLightScheduleRow(Context& context);
    ~NightLightScheduleRow() override;
    NightLightScheduleRow(const NightLightScheduleRow&) = delete;
    NightLightScheduleRow& operator=(const NightLightScheduleRow&) = delete;

  private:
    void refresh();

    Context& context_;
    ui::Button button_;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::settings
