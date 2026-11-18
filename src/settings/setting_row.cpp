#include "settings/setting_row.hpp"

#include "core/color.hpp"
#include "core/config/snapshot.hpp"
#include "core/glyphs.hpp"
#include "core/tokens.hpp"
#include "ui/components/color_button.hpp"
#include "ui/components/dropdown.hpp"
#include "ui/components/font_dropdown.hpp"
#include "ui/components/segmented.hpp"
#include "ui/components/slider.hpp"
#include "ui/components/stepper.hpp"
#include "ui/components/switch.hpp"
#include "ui/components/text_field.hpp"
#include "ui/components/tooltip.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <glibmm/main.h>
#include <gtk/gtk.h>

namespace shelly::settings {

  namespace {

    using config::Value;

    constexpr std::string_view kFontFamilyKey = "appearance.font_family";
    constexpr std::string_view kSystemFontSizeKey = "appearance.system_font_size";
    constexpr std::string_view kThicknessKey = "bar.thickness";
    constexpr std::string_view kPositionKey = "bar.position";

    // A value as the bare text a choice control uses for its ids: top, true, 500.
    std::string bare_literal(const Value& value) {
      if (const auto* text = std::get_if<std::string>(&value)) {
        return *text;
      }
      return config::to_toml_literal(value);
    }

    // Single-line fields show a line break as \n (the clock's two-line format), and a
    // backslash as \\, so what is typed is what is stored.
    std::string escape_text(const std::string& text) {
      std::string out;
      for (const char c : text) {
        if (c == '\\') {
          out += "\\\\";
        } else if (c == '\n') {
          out += "\\n";
        } else {
          out.push_back(c);
        }
      }
      return out;
    }

    std::string unescape_text(std::string_view text) {
      std::string out;
      for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 1 < text.size() && (text[i + 1] == 'n' || text[i + 1] == '\\')) {
          out.push_back(text[i + 1] == 'n' ? '\n' : '\\');
          ++i;
          continue;
        }
        out.push_back(text[i]);
      }
      return out;
    }

    // "\"Mars/Base\" is not a time zone this system knows; using the default \"\"" reads,
    // in a tooltip, as: "\"Mars/Base\" is not a time zone this system knows."
    std::string reason_for_people(std::string message) {
      const std::size_t cut = message.find(';');
      if (cut != std::string::npos) {
        message.resize(cut);
      }
      if (!message.empty() && message.front() >= 'a' && message.front() <= 'z') {
        message.front() = static_cast<char>(message.front() - 'a' + 'A');
      }
      return message + ".";
    }

    void set_accessible_label(Gtk::Widget& widget, const std::string& label) {
      gtk_accessible_update_property(GTK_ACCESSIBLE(widget.gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, label.c_str(), -1);
    }

    std::string unit_suffix(const std::string& unit) { return unit.empty() ? std::string{} : " " + unit; }

  } // namespace

  SettingRow::SettingRow(Context& context, const config::Setting& setting)
      : ui::Row(setting.label, setting.description), context_(context), setting_(setting),
        controls_(Gtk::Orientation::HORIZONTAL, tokens::space_2),
        reset_(glyphs::glyph("arrow-back-up"), "Reset to default", ui::IconButton::Size::Small) {
    add_css_class("shelly-settings-row");
    controls_.set_valign(Gtk::Align::CENTER);
    controls_.set_halign(Gtk::Align::END);

    // SET-12: back to the default by removing the key from the file (D17).
    reset_.set_visible(false);
    reset_.signal_clicked().connect([this] {
      flush();
      context_.store.reset(setting_.key);
      focus_control(); // The button hides itself; focus goes on to the control.
    });
    controls_.append(reset_);

    build_control();
    set_control(controls_);
    connect_sources();
    refresh();
  }

  SettingRow::~SettingRow() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    // A slider let go just before the window closed still gets its last value written.
    throttle_.disconnect();
    if (pending_) {
      context_.store.set(setting_.key, std::move(*pending_));
    }
  }

  void SettingRow::build_control() {
    using config::Control;
    using config::Type;
    const config::Setting& s = setting_;

    switch (s.control) {
    case Control::Switch: {
      auto* control = Gtk::make_managed<ui::Switch>();
      control->property_active().signal_changed().connect([this, control] {
        if (!updating_) {
          write(control->get_active());
        }
      });
      show_ = [control](const Value& value) { control->set_active(std::get<bool>(value)); };
      control_ = control;
      break;
    }

    case Control::Stepper: {
      const int minimum = static_cast<int>(s.minimum.value_or(0.0));
      const int maximum = static_cast<int>(s.maximum.value_or(minimum));
      auto* control = Gtk::make_managed<ui::Stepper>(minimum, maximum, static_cast<int>(s.step));
      control->set_unit(unit_suffix(s.unit));
      control->signal_value_changed().connect([this](int value) { write(static_cast<std::int64_t>(value)); });
      show_ = [control](const Value& value) { control->set_value(static_cast<int>(std::get<std::int64_t>(value))); };
      control_ = control;
      break;
    }

    case Control::Slider: {
      const double minimum = s.minimum.value_or(0.0);
      const double maximum = s.maximum.value_or(1.0);
      // One step per displayed unit: 1 % of an opacity stored as 0.0 to 1.0.
      const double step = s.slider_step > 0.0
          ? s.slider_step
          : (s.display_scale > 1.0 ? 1.0 / s.display_scale : (maximum - minimum) / 100.0);
      auto* control = Gtk::make_managed<ui::Slider>(minimum, maximum, step);
      control->set_unit(unit_suffix(s.unit), s.display_scale);
      control->signal_value_changed().connect([this](double value) { write_soon(value); });
      show_ = [control](const Value& value) {
        const auto* integer = std::get_if<std::int64_t>(&value);
        control->set_value(integer != nullptr ? static_cast<double>(*integer) : std::get<double>(value));
      };
      control_ = control;
      break;
    }

    case Control::Segmented: {
      auto* control = Gtk::make_managed<ui::Segmented>();
      for (const config::Choice& choice : s.choices) {
        control->add_option(choice.value, choice.label);
      }
      control->signal_changed().connect([this](const std::string& id) {
        if (const std::optional<Value> value = config::value_from_literal(setting_, id)) {
          write(*value);
        }
      });
      show_ = [control](const Value& value) { control->set_selected(bare_literal(value)); };
      control_ = control;
      break;
    }

    case Control::Dropdown:
    case Control::ColorDropdown: {
      auto* control = Gtk::make_managed<ui::Dropdown>();
      std::vector<ui::Dropdown::Item> items;
      for (const config::IntChoice& choice : s.int_choices) {
        items.push_back(ui::Dropdown::Item{std::to_string(choice.value), choice.label});
      }
      for (const config::Choice& choice : s.choices) {
        ui::Dropdown::Item item{choice.value, choice.label};
        item.group = choice.group;
        if (s.control == Control::ColorDropdown) {
          item.swatch = tokens::color_for_role(choice.value); // WS-15: each colour with its swatch.
        }
        items.push_back(std::move(item));
      }
      control->set_items(std::move(items));
      control->signal_changed().connect([this](const std::string& id) {
        if (const std::optional<Value> value = config::value_from_literal(setting_, id)) {
          write(*value);
        }
      });
      show_ = [control](const Value& value) { control->set_selected(bare_literal(value)); };
      control_ = control;
      break;
    }

    case Control::FontDropdown: {
      auto* control = Gtk::make_managed<ui::FontDropdown>();
      control->signal_changed().connect([this](const std::string& family) { write(family); });
      show_ = [control](const Value& value) { control->set_family(std::get<std::string>(value)); };
      control_ = control;
      break;
    }

    case Control::ColorButton: {
      auto* control = Gtk::make_managed<ui::ColorButton>();
      if (s.type == Type::ColorSpec) {
        // A palette role or a hex colour (NOT-02, OSD-01).
        control->allow_roles();
        control->signal_value_changed().connect([this](const std::string& value) { write(value); });
        show_ = [control](const Value& value) { control->set_value(std::get<std::string>(value)); };
      } else {
        control->signal_changed().connect([this](Rgba color) { write(to_hex(color)); });
        show_ = [control](const Value& value) {
          if (const std::optional<Rgba> color = parse_hex_color(std::get<std::string>(value))) {
            control->set_color(*color);
          }
        };
      }
      control_ = control;
      break;
    }

    case Control::TextField:
    case Control::TimeField: {
      auto* control = Gtk::make_managed<ui::TextField>();
      control->set_size_request(tokens::field_width, -1);
      if (s.type == Type::Time) {
        control->set_placeholder("HH:MM");
      } else if (s.type == Type::TimeZone) {
        control->set_placeholder("System time zone");
      }
      control->signal_committed().connect([this, control](const Glib::ustring& text) {
        const config::Checked checked = config::check_value(setting_, unescape_text(text.raw()));
        if (checked.outcome == config::Checked::Outcome::Rejected) {
          // Not written: the field keeps the text, marked, until it is fixed or reset.
          control->set_error(reason_for_people(checked.message));
          return;
        }
        write(checked.value);
      });
      show_ = [control](const Value& value) { control->set_text(escape_text(std::get<std::string>(value))); };
      control_ = control;
      break;
    }

    case Control::Custom:
      // Edited by a bespoke editor (the widget editor), never built as a row.
      break;
    }

    if (control_ != nullptr) {
      set_accessible_label(*control_, s.label);
      controls_.append(*control_);
    }
  }

  bool SettingRow::focus_control() {
    return control_ != nullptr && control_->child_focus(Gtk::DirectionType::TAB_FORWARD);
  }

  void SettingRow::connect_sources() {
    config::Store& store = context_.store;
    const auto on_change = [this] { refresh(); };
    connections_.push_back(store.connect(setting_.key, on_change));
    for (const std::optional<config::Condition>* condition : {&setting_.visible_when, &setting_.enabled_when}) {
      if (condition->has_value()) {
        connections_.push_back(store.connect((*condition)->key, on_change));
      }
    }
    if (setting_.key == kThicknessKey) {
      connections_.push_back(store.connect(kPositionKey, on_change)); // The label follows the position.
    }
    if (setting_.key == kFontFamilyKey || setting_.key == kSystemFontSizeKey) {
      connections_.push_back(context_.system_font.signal_changed().connect(on_change)); // APP-04
    }
  }

  config::Value SettingRow::shown_value() const {
    const config::Snapshot& snapshot = context_.store.snapshot();
    Value value = snapshot.get(setting_.key);

    // WS-13: a row disabled by its condition may show a forced value (labels on in Minimal).
    const std::optional<config::Condition>& enabled = setting_.enabled_when;
    if (enabled && !enabled->forced.empty() && !snapshot.holds(*enabled)) {
      if (std::optional<Value> forced = config::value_from_literal(setting_, enabled->forced)) {
        value = std::move(*forced);
      }
    }

    // APP-04: "leave as it is" shows what the system font is now.
    if (setting_.key == kFontFamilyKey && std::get<std::string>(value).empty()) {
      if (const std::optional<services::FontName> font = context_.system_font.current()) {
        value = font->family;
      }
    }
    if (setting_.key == kSystemFontSizeKey && std::get<std::int64_t>(value) == 0) {
      const auto minimum = static_cast<std::int64_t>(setting_.minimum.value_or(0.0));
      const auto maximum = static_cast<std::int64_t>(setting_.maximum.value_or(0.0));
      std::int64_t size = minimum;
      if (const std::optional<services::FontName> font = context_.system_font.current()) {
        size = std::clamp(static_cast<std::int64_t>(std::llround(font->size)), minimum, maximum);
      }
      value = size;
    }
    return value;
  }

  std::optional<std::string> SettingRow::unavailable_reason() const {
    // APP-06: without the GSettings schema the family still applies to Shelly, but the
    // size has nowhere to go.
    if (setting_.key == kSystemFontSizeKey && !context_.system_font.available()) {
      return "Not available: the GNOME interface settings (org.gnome.desktop.interface) are not installed.";
    }
    return std::nullopt;
  }

  void SettingRow::refresh() {
    const config::Snapshot& snapshot = context_.store.snapshot();

    // SET-11: "shown only when".
    if (setting_.visible_when) {
      set_visible(snapshot.holds(*setting_.visible_when));
    }

    // BAR-01: the thickness is the bar's width on a vertical bar.
    if (setting_.key == kThicknessKey) {
      const std::string& position = snapshot.get_string(kPositionKey);
      set_label(position == "left" || position == "right" ? "Width" : "Height");
    }

    bool enabled = true;
    std::string reason;
    if (const std::optional<std::string> unavailable = unavailable_reason()) {
      // SET-15: shown, disabled, with a short reason in place of the description.
      enabled = false;
      set_description(*unavailable);
    } else {
      set_description(setting_.description);
      if (setting_.enabled_when && !snapshot.holds(*setting_.enabled_when)) {
        enabled = false;
        reason = setting_.enabled_when->reason;
      }
    }
    set_enabled(enabled);
    set_note(reason);

    // While a slider value waits for its write, the store still holds an older one.
    if (show_ && !pending_) {
      updating_ = true;
      show_(shown_value());
      updating_ = false;
    }

    reset_.set_visible(snapshot.get(setting_.key) != setting_.fallback);
  }

  void SettingRow::write(config::Value value) {
    if (!context_.store.set(setting_.key, std::move(value))) {
      refresh(); // Refused: show what is really in effect.
    }
  }

  // SET-10: sliders are debounced. The first movement starts the clock; whatever the
  // value is when it runs out is written.
  void SettingRow::write_soon(config::Value value) {
    if (updating_) {
      return;
    }
    pending_ = std::move(value);
    if (!throttle_.connected()) {
      throttle_ = Glib::signal_timeout().connect(
          [this] {
            flush();
            return false;
          },
          kSliderWriteIntervalMs
      );
    }
  }

  void SettingRow::flush() {
    throttle_.disconnect();
    if (pending_) {
      Value value = std::move(*pending_);
      pending_.reset();
      write(std::move(value));
    }
  }

} // namespace shelly::settings
