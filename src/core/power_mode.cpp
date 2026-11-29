#include "core/power_mode.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace shelly::power_mode {

  namespace {

    int whole_hertz(int mhz) { return static_cast<int>(std::lround(mhz / 1000.0)); }

    bool keeps_profile(const Wanted& wanted) { return wanted.profile.empty() || wanted.profile == kUnchanged; }

    // On with a mode of its own: the only state a rate can be read from and set in.
    bool usable(const std::optional<Panel>& panel) { return panel && panel->enabled && panel->current.has_value(); }

  } // namespace

  bool is_builtin(std::string_view connector) {
    // The kernel's names for internal panels: embedded DisplayPort, LVDS and MIPI DSI.
    return connector.starts_with("eDP") || connector.starts_with("LVDS") || connector.starts_with("DSI");
  }

  std::vector<Rate> rates(const Panel& panel) {
    std::vector<Rate> out;
    if (panel.modes.empty()) {
      return out;
    }
    std::size_t reference = panel.current.value_or(panel.preferred.value_or(0));
    if (reference >= panel.modes.size()) {
      reference = 0;
    }
    // Ascending, one entry per exact rate, the mode in use winning a tie.
    for (const battery::RateChoice& exact : battery::rate_choices(panel.modes, reference)) {
      const bool current = panel.current.has_value() && *panel.current == exact.mode_index;
      const int hz = whole_hertz(exact.refresh_mhz);
      if (out.empty() || out.back().hz != hz) {
        out.push_back({hz, exact.mode_index, current});
        continue;
      }
      Rate& same = out.back();
      if (same.current) {
        continue;
      }
      const auto distance = [&panel, hz](std::size_t index) {
        return std::abs(panel.modes[index].refresh_mhz - hz * 1000);
      };
      if (current || distance(exact.mode_index) < distance(same.mode_index)) {
        same.mode_index = exact.mode_index;
        same.current = current;
      }
    }
    return out;
  }

  std::optional<std::size_t> mode_for(const Panel& panel, int hz) {
    for (const Rate& rate : rates(panel)) {
      if (rate.hz == hz) {
        return rate.mode_index;
      }
    }
    return std::nullopt;
  }

  const Wanted& Machine::current() const {
    return source_ == Source::Battery ? settings_.battery : settings_.plugged_in;
  }

  Effects Machine::configure(const Settings& settings) {
    const Wanted before = current();
    settings_ = settings;
    const Wanted& now = current();
    rate_due_ = rate_due_ || now.refresh_hz != before.refresh_hz;
    profile_due_ = profile_due_ || now.profile != before.profile;
    return evaluate();
  }

  Effects Machine::set_source(Source source) {
    source_ = source;
    if (source != Source::Unknown && source != last_known_) {
      last_known_ = source;
      rate_due_ = true;
      profile_due_ = true;
    }
    return evaluate();
  }

  Effects Machine::set_panel(std::optional<Panel> panel) {
    // A panel that only loses its current mode for a moment has not gone anywhere: what
    // is in effect on it, a rate chosen by hand included, stays (PWR-35).
    const bool was_on = panel_ && panel_->enabled;
    const bool is_on = panel && panel->enabled;
    const bool another = panel && panel_ && panel->name != panel_->name;
    panel_ = std::move(panel);
    requested_.reset(); // The panel has spoken: what it says is what is in effect.
    if (is_on && (!was_on || another)) {
      rate_due_ = true;
    }
    return evaluate();
  }

  Effects Machine::set_profiles(std::vector<std::string> offered, std::string active) {
    const bool appeared = offered_.empty() && !offered.empty();
    offered_ = std::move(offered);
    active_ = std::move(active);
    if (appeared) {
      profile_due_ = true;
    }
    return evaluate();
  }

  Effects Machine::set_screens_off(bool off) {
    screens_off_ = off;
    return evaluate();
  }

  Effects Machine::evaluate() {
    Effects out;
    if (source_ == Source::Unknown) {
      return out;
    }
    const Wanted& wanted = current();

    if (rate_due_) {
      if (wanted.refresh_hz <= 0) {
        rate_due_ = false;
      } else if (usable(panel_) && !screens_off_) {
        rate_due_ = false;
        if (const std::optional<std::size_t> mode = mode_for(*panel_, wanted.refresh_hz)) {
          if (*mode != requested_.value_or(*panel_->current)) {
            out.mode = mode;
            requested_ = mode;
          }
        } else {
          out.rate_not_offered = wanted.refresh_hz;
        }
      }
    }

    if (profile_due_) {
      if (keeps_profile(wanted)) {
        profile_due_ = false;
      } else if (!offered_.empty()) {
        profile_due_ = false;
        if (std::ranges::find(offered_, wanted.profile) == offered_.end()) {
          out.profile_not_offered = wanted.profile;
        } else if (wanted.profile != active_) {
          out.profile = wanted.profile;
        }
      }
    }
    return out;
  }

} // namespace shelly::power_mode
