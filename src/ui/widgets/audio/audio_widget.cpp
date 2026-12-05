#include "ui/widgets/audio/audio_widget.hpp"

#include "core/audio.hpp"
#include "core/tokens.hpp"
#include "ui/components/accessible.hpp"
#include "ui/components/card.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/panel.hpp"
#include "ui/components/slider.hpp"
#include "ui/panels/throttle.hpp"

#include <format>
#include <gtkmm/label.h>
#include <memory>
#include <vector>

namespace shelly::ui::bar {

  namespace {

    using Direction = services::AudioService::Direction;

    // The reference writes a dragged level at most every 16 ms (kVolumeCommitInterval).
    constexpr unsigned int kDragWriteMs = 16;

    // One row of the popup (AUD-03), the inside of its card: the title, the default
    // device's name, its level as a draggable bar with the percentage, and a mute button.
    class LevelSection : public Gtk::Box {
    public:
      LevelSection(services::AudioService& audio, Direction direction)
          : Gtk::Box(Gtk::Orientation::VERTICAL, tokens::space_1), audio_(audio), direction_(direction),
            slider_(0.0, 1.0, 0.01), mute_(
                                         output() ? glyphs::glyph("volume") : glyphs::glyph("microphone"),
                                         output() ? "Mute output" : "Mute input"
                                     ),
            throttle_(kDragWriteMs, [this](double level) { audio_.set_level(direction_, level); }) {
        add_css_class("shelly-audio-section");

        title_.set_text(output() ? "Output" : "Input");
        title_.add_css_class("shelly-title");
        title_.set_xalign(0.0F);
        append(title_);

        device_.add_css_class("shelly-caption");
        device_.add_css_class("shelly-dim");
        device_.set_xalign(0.0F);
        device_.set_ellipsize(Pango::EllipsizeMode::MIDDLE);
        device_.set_single_line_mode(true);
        append(device_);

        auto* controls = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
        controls->set_margin_top(tokens::space_1); // 8 under the name, twice the gap above it.
        slider_.set_hexpand(true);
        set_accessible_label(slider_.scale(), output() ? "Output volume" : "Input volume"); // NFR-06
        slider_.set_formatter([](double level) { return std::format("{} %", audio::percent(level)); });
        slider_.signal_value_changed().connect([this](double level) { throttle_.push(level); });
        controls->append(slider_);
        mute_.signal_clicked().connect([this] {
          const services::AudioDevice& device = audio_.device(direction_);
          audio_.set_muted(direction_, !device.muted);
        });
        controls->append(mute_);
        append(*controls);

        changed_ = audio_.signal_changed().connect([this] { refresh(); });
        refresh();
      }

      ~LevelSection() override {
        changed_.disconnect();
        throttle_.flush(); // A drag cut short by closing the popup still lands.
      }

      LevelSection(const LevelSection&) = delete;
      LevelSection& operator=(const LevelSection&) = delete;

    private:
      [[nodiscard]] bool output() const { return direction_ == Direction::Output; }

      void refresh() {
        const services::AudioDevice& device = audio_.device(direction_);
        const std::string label =
            device.present ? device.label : (output() ? "No output device selected" : "No input device selected");
        device_.set_text(label);
        set_tooltip_text_if_cut(label);

        slider_.set_sensitive(device.present);
        mute_.set_sensitive(device.present);
        // Leave the thumb alone while it is being dragged: the device's echo lags behind.
        const bool dragging = (slider_.scale().get_state_flags() & Gtk::StateFlags::ACTIVE) == Gtk::StateFlags::ACTIVE;
        if (!dragging) {
          slider_.set_value(device.present ? device.level : 0.0);
        }

        // The button shows the state, as the reference's: the plain glyph while sound
        // passes, the crossed one while muted, then in the error colour. A headset on
        // headphones, as on the bar (AUD-05).
        if (output() && device.headphones) {
          mute_.set_glyph(device.muted ? glyphs::glyph("headset-off") : glyphs::glyph("headset"));
        } else if (output()) {
          mute_.set_glyph(device.muted ? glyphs::glyph("volume-off") : glyphs::glyph("volume"));
        } else {
          mute_.set_glyph(device.muted ? glyphs::glyph("microphone-off") : glyphs::glyph("microphone"));
        }
        mute_.set_name_text(std::format("{} {}", device.muted ? "Unmute" : "Mute", output() ? "output" : "input"));
        if (device.muted) {
          mute_.add_css_class("muted");
        } else {
          mute_.remove_css_class("muted");
        }
      }

      void set_tooltip_text_if_cut(const std::string& label) { device_.set_tooltip_text(label); }

      services::AudioService& audio_;
      Direction direction_;
      Gtk::Label title_;
      Gtk::Label device_;
      Slider slider_;
      IconButton mute_;
      Throttle throttle_;
      sigc::connection changed_;
    };

    // Output and Input, each in its own card, as the reference's Audio tab has them (D308).
    Gtk::Widget* build_popup(services::AudioService& audio) {
      auto* panel = Gtk::make_managed<Panel>();
      panel->add_css_class("shelly-popup");
      panel->add_css_class("shelly-audio-popup");
      for (const Direction direction : {Direction::Output, Direction::Input}) {
        auto* card = Gtk::make_managed<Card>();
        card->add(*Gtk::make_managed<LevelSection>(audio, direction));
        panel->add(*card);
      }
      return panel;
    }

  } // namespace

  AudioWidget::AudioWidget(const Context& context)
      : BarWidget(context, "audio"), audio_(context.services.audio), icon_(glyphs::glyph("volume"), IconSize::Inherit),
        value_(context.vertical()) {
    add_css_class("shelly-audio");
    icon_.set_halign(Gtk::Align::CENTER);
    append(icon_);
    append(value_);
    watch("widget.audio.show_percentage", [this] { refresh(); });
    keep(audio_.signal_changed().connect([this] { refresh(); }));
    refresh();
  }

  void AudioWidget::primary_click() {
    services::AudioService& audio = audio_;
    toggle_panel("audio", [&audio] { return build_popup(audio); });
  }

  // DS-44 (D266): mutes or unmutes the default output, as the reference does.
  void AudioWidget::secondary_click() {
    const services::AudioDevice& output = audio_.output();
    if (output.present) {
      audio_.set_muted(services::AudioService::Direction::Output, !output.muted);
    }
  }

  // DS-44: scroll down lowers the level. The host's steps are positive downwards.
  void AudioWidget::scroll(int steps) { audio_.scroll_output(-steps); }

  void AudioWidget::refresh() {
    // WGT-03: no PipeWire, no widget.
    set_available(audio_.available());

    const services::AudioDevice& output = audio_.output();
    icon_.set_glyph(audio::output_glyph(output.present ? output.level : 0.0, output.muted, output.headphones));
    value_.set_visible(settings().get_bool("widget.audio.show_percentage") && output.present);
    value_.set_percent(output.present ? std::optional<double>{audio::percent(output.level)} : std::nullopt);
    if (output.present && output.muted) {
      add_css_class("muted");
    } else {
      remove_css_class("muted");
    }
    set_widget_tooltip(audio::output_tooltip(output.present, output.label, output.level, output.muted));
  }

} // namespace shelly::ui::bar
