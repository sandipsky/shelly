#pragma once

#include "ui/bar/bar_widget.hpp"

#include <memory>
#include <string_view>

namespace shelly::ui::bar {

  // Builds the widget with the given id (WGT-01), or nothing for a widget that does
  // not exist yet: each milestone adds its widgets here. The set is closed: there are
  // exactly seventeen ids, and nothing outside the schema's list is ever built.
  [[nodiscard]] std::unique_ptr<BarWidget> create_widget(std::string_view id, const Context& context);

} // namespace shelly::ui::bar
