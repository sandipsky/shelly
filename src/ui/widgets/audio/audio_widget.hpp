#pragma once

#include "services/audio_service.hpp"
#include "ui/bar/bar_widget.hpp"
#include "ui/bar/percent_label.hpp"
#include "ui/components/icon.hpp"

namespace shelly::ui::bar {

  // The Audio widget (AUD-01 to AUD-04; docs/parity/audio.md): a speaker glyph for the
  // default output's level and mute, with an optional percentage.
  //
  //   left click   the Output and Input popup (AUD-03)
  //   right click  mute or unmute the default output (D266)
  //   scroll       output level, 5 % a step, never above 100 % (AUD-02)
  //
  // Muted, glyph and percentage take the error colour, the reference's mute colour. With
  // PipeWire unavailable the widget takes no space (WGT-03).
  class AudioWidget final : public BarWidget {
  public:
    explicit AudioWidget(const Context& context);

    void primary_click() override;
    void secondary_click() override;
    void scroll(int steps) override;

  private:
    void refresh();

    services::AudioService& audio_;
    Icon icon_;
    PercentLabel value_;
  };

} // namespace shelly::ui::bar
