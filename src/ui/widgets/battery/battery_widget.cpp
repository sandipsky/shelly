#include "ui/widgets/battery/battery_widget.hpp"

#include "core/battery.hpp"
#include "core/tokens.hpp"
#include "ui/components/accessible.hpp"
#include "ui/components/card.hpp"
#include "ui/components/dropdown.hpp"
#include "ui/components/panel.hpp"
#include "ui/components/progress_bar.hpp"
#include "ui/components/row.hpp"
#include "ui/components/segmented.hpp"
#include "ui/components/slider.hpp"
#include "ui/panels/throttle.hpp"

#include <algorithm>
#include <format>
#include <gtkmm/label.h>
#include <initializer_list>
#include <string>
#include <vector>

namespace shelly::ui::bar {

  namespace {

    // A dragged brightness is written at most this often, as the reference's slider.
    constexpr unsigned int kDragWriteMs = 16;
    // BAT-03 row 4: more rates than this do not fit a segmented control in the popup.
    constexpr std::size_t kMaxRateSegments = 5;

    struct Rows {
      bool battery = false;
      bool brightness = false;
      bool profiles = false;
      bool rates = false;
      bool health = false;

      [[nodiscard]] bool any() const { return battery || brightness || profiles || rates || health; }
    };

    const compositor::Output* find_output(const compositor::Backend& backend, const std::string& name) {
      for (const compositor::Output& output : backend.outputs()) {
        if (output.name == name) {
          return &output;
        }
      }
      return nullptr;
    }

    std::vector<battery::RateChoice> rates_of(const compositor::Backend& backend, const std::string& name) {
      const compositor::Output* output = find_output(backend, name);
      if (output == nullptr || !output->enabled || output->current < 0) {
        return {};
      }
      std::vector<battery::Mode> modes;
      for (const compositor::OutputMode& mode : output->modes) {
        modes.push_back({mode.width, mode.height, mode.refresh_mhz});
      }
      return battery::rate_choices(modes, static_cast<std::size_t>(output->current));
    }

    // Which popup rows have something to show on the bar of `output` (BAT-03, BAT-05).
    Rows rows_for(const Services& services, const std::string& output) {
      Rows rows;
      rows.battery = services.upower.battery().has_value();
      rows.brightness = services.brightness.available(output);
      rows.profiles = services.power_profiles.available();
      rows.rates = rates_of(services.compositor, output).size() >= 2;
      rows.health = services.upower.health().has_value();
      return rows;
    }

    // One block of the controls card: its name over its control, or with the control at
    // the end of the name's line when that is narrow (`end`). The card draws the hairline
    // between blocks.
    Gtk::Box* section(const Glib::ustring& title, Gtk::Widget& control, Gtk::Widget* end = nullptr) {
      auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, tokens::space_2);
      box->add_css_class("shelly-battery-section");
      auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
      auto* heading = Gtk::make_managed<Gtk::Label>(title);
      heading->add_css_class("shelly-row-label");
      heading->set_xalign(0.0F);
      heading->set_hexpand(true);
      line->append(*heading);
      if (end != nullptr) {
        end->set_valign(Gtk::Align::CENTER);
        line->append(*end);
      }
      box->append(*line);
      box->append(control);
      return box;
    }

    // The popup (BAT-03): its five rows, in order, each shown only when it applies, in
    // three cards (D307): the battery; brightness, power profile and refresh rate; health.
    class BatteryPopup : public Panel {
    public:
      BatteryPopup(const Services& services, std::string output)
          : services_(services), output_(std::move(output)), battery_box_(Gtk::Orientation::VERTICAL, tokens::space_4),
            battery_line_(Gtk::Orientation::HORIZONTAL, tokens::space_3),
            battery_icon_(glyphs::glyph("battery"), IconSize::Large), battery_text_(Gtk::Orientation::VERTICAL, 0),
            brightness_(0.0, 1.0, 0.01), brightness_line_(Gtk::Orientation::HORIZONTAL, tokens::space_2),
            brightness_icon_(glyphs::glyph("brightness-up"), IconSize::Panel), profile_holder_(), rate_holder_(),
            health_("Battery health"),
            throttle_(kDragWriteMs, [this](double level) { services_.brightness.set_level(output_, level); }) {
        add_css_class("shelly-popup");
        add_css_class("shelly-battery-popup");

        // 1 Battery: the glyph on a tinted disc, the percentage over the state; then the
        // level.
        battery_icon_.add_css_class("shelly-battery-badge");
        battery_icon_.set_valign(Gtk::Align::CENTER);
        battery_percent_.add_css_class("shelly-heading");
        battery_percent_.add_css_class("shelly-numeric");
        battery_percent_.set_xalign(0.0F);
        battery_state_.add_css_class("shelly-dim");
        battery_state_.set_xalign(0.0F);
        battery_state_.set_ellipsize(Pango::EllipsizeMode::END);
        battery_text_.set_valign(Gtk::Align::CENTER);
        battery_text_.set_hexpand(true);
        battery_text_.append(battery_percent_);
        battery_text_.append(battery_state_);
        battery_line_.append(battery_icon_);
        battery_line_.append(battery_text_);
        battery_box_.add_css_class("shelly-battery-status");
        battery_box_.append(battery_line_);
        battery_box_.append(battery_level_);
        battery_card_.add(battery_box_);
        add(battery_card_);

        // 2 Brightness.
        brightness_.set_hexpand(true);
        set_accessible_label(brightness_.scale(), "Brightness"); // NFR-06
        brightness_.set_formatter([](double level) { return std::format("{} %", battery::rounded(level * 100.0)); });
        brightness_.signal_value_changed().connect([this](double level) { throttle_.push(level); });
        brightness_icon_.set_valign(Gtk::Align::CENTER);
        brightness_line_.append(brightness_icon_);
        brightness_line_.append(brightness_);
        brightness_section_ = section("Brightness", brightness_line_);
        controls_card_.add(*brightness_section_);

        // 3 Power profile and 4 Refresh rate: their controls are rebuilt when the
        // choices change.
        profile_section_ = section("Power profile", profile_holder_);
        controls_card_.add(*profile_section_);
        rate_section_ = section("Refresh rate", rate_holder_, &rate_end_);
        controls_card_.add(*rate_section_);
        add(controls_card_);

        // 5 Battery health.
        health_value_.add_css_class("shelly-numeric");
        health_.set_control(health_value_);
        health_card_.add(health_);
        add(health_card_);

        connections_.push_back(services_.upower.signal_changed().connect([this] { refresh(); }));
        connections_.push_back(services_.brightness.signal_changed().connect([this] { refresh(); }));
        connections_.push_back(services_.power_profiles.signal_changed().connect([this] { refresh(); }));
        connections_.push_back(services_.compositor.signal_outputs_changed().connect([this] { refresh(); }));
        refresh();
      }

      ~BatteryPopup() override {
        for (sigc::connection& connection : connections_) {
          connection.disconnect();
        }
        throttle_.flush();
      }

      BatteryPopup(const BatteryPopup&) = delete;
      BatteryPopup& operator=(const BatteryPopup&) = delete;

    private:
      void refresh() {
        const Rows rows = rows_for(services_, output_);
        // A popup about power on a machine without a battery is not called "Battery".
        set_title(rows.battery ? "Battery" : "Power");
        refresh_battery(rows.battery);
        refresh_brightness(rows.brightness);
        refresh_profiles(rows.profiles);
        refresh_rates(rows.rates);
        refresh_health(rows.health);
        controls_card_.set_visible(rows.brightness || rows.profiles || rows.rates);
      }

      void refresh_battery(bool shown) {
        battery_card_.set_visible(shown);
        if (!shown) {
          return;
        }
        const battery::Battery& battery = *services_.upower.battery();
        battery_icon_.set_glyph(battery::glyph(battery));
        battery_percent_.set_text(std::format("{} %", battery::rounded(battery.percentage)));
        battery_state_.set_text(battery::state_text(battery));
        battery_level_.set_fraction(std::clamp(battery.percentage / 100.0, 0.0, 1.0));
        const bool low = battery.state == battery::State::Discharging
            && battery::rounded(battery.percentage) <= battery::kPopupLowPercent;
        for (Gtk::Widget* widget : std::initializer_list<Gtk::Widget*>{&battery_icon_, &battery_level_}) {
          if (low) {
            widget->add_css_class("low");
          } else {
            widget->remove_css_class("low");
          }
        }
      }

      void refresh_brightness(bool shown) {
        brightness_section_->set_visible(shown);
        if (!shown) {
          return;
        }
        // Not under the pointer while it drags: the device's echo lags behind.
        const bool dragging =
            (brightness_.scale().get_state_flags() & Gtk::StateFlags::ACTIVE) == Gtk::StateFlags::ACTIVE;
        if (!dragging) {
          brightness_.set_value(services_.brightness.level(output_).value_or(0.0));
        }
      }

      void refresh_profiles(bool shown) {
        profile_section_->set_visible(shown);
        if (!shown) {
          return;
        }
        const std::vector<std::string>& profiles = services_.power_profiles.profiles();
        if (profiles != shown_profiles_) {
          shown_profiles_ = profiles;
          while (Gtk::Widget* child = profile_holder_.get_first_child()) {
            profile_holder_.remove(*child);
          }
          auto* control = Gtk::make_managed<Segmented>();
          for (const std::string& profile : profiles) {
            control->add_option(profile, services::profile_label(profile));
          }
          control->set_hexpand(true);
          control->set_halign(Gtk::Align::FILL); // The whole width of the popup, not a row's end.
          control->signal_changed().connect([this](const std::string& profile) {
            services_.power_profiles.set_active(profile);
          });
          profile_holder_.append(*control);
          profiles_ = control;
        }
        profiles_->set_selected(services_.power_profiles.active());
      }

      void refresh_rates(bool shown) {
        rate_section_->set_visible(shown);
        if (!shown) {
          return;
        }
        const std::vector<battery::RateChoice> choices = rates_of(services_.compositor, output_);
        std::vector<std::string> labels;
        std::string current;
        for (const battery::RateChoice& choice : choices) {
          labels.push_back(choice.label);
          if (choice.current) {
            current = std::to_string(choice.mode_index);
          }
        }
        if (labels != shown_rates_) {
          shown_rates_ = labels;
          for (Gtk::Box* holder : {&rate_holder_, &rate_end_}) {
            while (Gtk::Widget* child = holder->get_first_child()) {
              holder->remove(*child);
            }
          }
          rate_segments_ = nullptr;
          rate_dropdown_ = nullptr;
          const auto pick = [this](const std::string& mode) {
            services_.compositor.set_output_mode(output_, std::stoul(mode));
          };
          // More rates than fit side by side go into a dropdown (D130), at the end of the
          // name's line; the segments take the line below.
          const bool segmented = choices.size() <= kMaxRateSegments;
          rate_holder_.set_visible(segmented);
          rate_end_.set_visible(!segmented);
          if (segmented) {
            rate_segments_ = Gtk::make_managed<Segmented>();
            for (const battery::RateChoice& choice : choices) {
              rate_segments_->add_option(std::to_string(choice.mode_index), choice.label);
            }
            rate_segments_->set_hexpand(true);
            rate_segments_->set_halign(Gtk::Align::FILL);
            rate_segments_->signal_changed().connect(pick);
            rate_holder_.append(*rate_segments_);
          } else {
            rate_dropdown_ = Gtk::make_managed<Dropdown>();
            std::vector<Dropdown::Item> items;
            for (const battery::RateChoice& choice : choices) {
              items.push_back({std::to_string(choice.mode_index), choice.label});
            }
            rate_dropdown_->set_items(std::move(items));
            rate_dropdown_->signal_changed().connect(pick);
            rate_end_.append(*rate_dropdown_);
          }
        }
        if (rate_segments_ != nullptr) {
          rate_segments_->set_selected(current);
        }
        if (rate_dropdown_ != nullptr) {
          rate_dropdown_->set_selected(current);
        }
      }

      void refresh_health(bool shown) {
        health_card_.set_visible(shown);
        if (!shown) {
          return;
        }
        const battery::Health& health = *services_.upower.health();
        health_value_.set_text(std::format("{} %", battery::rounded(health.percent)));
        health_.set_description(battery::health_detail(health));
      }

      Services services_;
      std::string output_;

      Card battery_card_;
      Gtk::Box battery_box_;
      Gtk::Box battery_line_;
      Icon battery_icon_;
      Gtk::Box battery_text_;
      Gtk::Label battery_percent_;
      Gtk::Label battery_state_;
      ProgressBar battery_level_;

      Card controls_card_;
      Slider brightness_;
      Gtk::Box brightness_line_;
      Icon brightness_icon_;
      Gtk::Box* brightness_section_ = nullptr;

      Gtk::Box profile_holder_;
      Gtk::Box* profile_section_ = nullptr;
      Segmented* profiles_ = nullptr;
      std::vector<std::string> shown_profiles_;

      Gtk::Box rate_holder_;
      Gtk::Box rate_end_;
      Gtk::Box* rate_section_ = nullptr;
      Segmented* rate_segments_ = nullptr;
      Dropdown* rate_dropdown_ = nullptr;
      std::vector<std::string> shown_rates_;

      Card health_card_;
      Row health_;
      Gtk::Label health_value_;

      Throttle throttle_;
      std::vector<sigc::connection> connections_;
    };

  } // namespace

  BatteryWidget::BatteryWidget(const Context& context)
      : BarWidget(context, "battery"), icon_(glyphs::glyph("battery"), IconSize::Inherit), value_(context.vertical()) {
    add_css_class("shelly-battery");
    icon_.set_halign(Gtk::Align::CENTER);
    append(icon_);
    append(value_);
    watch("widget.battery.show_percentage", [this] { refresh(); });
    keep(services().upower.signal_changed().connect([this] { refresh(); }));
    keep(services().brightness.signal_changed().connect([this] { refresh(); }));
    keep(services().power_profiles.signal_changed().connect([this] { refresh(); }));
    keep(compositor().signal_outputs_changed().connect([this] { refresh(); }));
    refresh();
  }

  void BatteryWidget::primary_click() {
    const Services& shared = services();
    const std::string output = context().output;
    toggle_panel("battery", [shared, output] { return Gtk::make_managed<BatteryPopup>(shared, output); });
  }

  // BAT-02: scroll up is brighter. The host's steps are positive downwards.
  void BatteryWidget::scroll(int steps) { services().brightness.step(context().output, -steps); }

  void BatteryWidget::refresh() {
    const services::UPowerService& upower = services().upower;
    const std::optional<battery::Battery>& battery = upower.battery();

    // WGT-03, BAT-05: without a battery the widget stays while its popup has something.
    set_available(rows_for(services(), context().output).any() || battery.has_value());

    if (!upower.running()) {
      // Not knowing is not the same as having no battery: no mains plug here.
      icon_.set_glyph(glyphs::glyph("battery-exclamation"));
      set_widget_tooltip("Battery status unavailable: UPower is not running");
    } else {
      icon_.set_glyph(battery::glyph(battery));
      set_widget_tooltip(battery::tooltip(battery));
    }

    value_.set_visible(battery.has_value() && settings().get_bool("widget.battery.show_percentage"));
    value_.set_percent(battery ? std::optional<double>{battery::rounded(battery->percentage)} : std::nullopt);
    if (battery && battery::is_low(*battery)) {
      add_css_class("low");
    } else {
      remove_css_class("low");
    }
  }

} // namespace shelly::ui::bar
