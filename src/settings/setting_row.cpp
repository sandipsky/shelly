#include "settings/setting_row.hpp"

#include "compositor/backend.hpp"
#include "core/color.hpp"
#include "core/config/snapshot.hpp"
#include "core/glyphs.hpp"
#include "core/night_light.hpp"
#include "core/paths.hpp"
#include "core/power_mode.hpp"
#include "core/sound.hpp"
#include "core/time_format.hpp"
#include "core/tokens.hpp"
#include "core/wallpaper.hpp"
#include "ui/components/chip_group.hpp"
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
#include <cstdlib>
#include <format>
#include <giomm/file.h>
#include <giomm/liststore.h>
#include <glibmm/main.h>
#include <glibmm/miscutils.h>
#include <gtk/gtk.h>
#include <gtkmm/filedialog.h>
#include <gtkmm/filefilter.h>
#include <gtkmm/window.h>

namespace shelly::settings {

  namespace {

    using config::Value;

    constexpr std::string_view kFontFamilyKey = "appearance.font_family";
    constexpr std::string_view kSystemFontSizeKey = "appearance.system_font_size";
    constexpr std::string_view kThicknessKey = "bar.thickness";
    constexpr std::string_view kPositionKey = "bar.position";
    constexpr std::string_view kDayTemperatureKey = "nightlight.temperature_day";
    constexpr std::string_view kNightTemperatureKey = "nightlight.temperature_night";

    // PWR-05 to PWR-08: lists whose choices are what this machine offers (PWR-32).
    bool is_power_rate(const config::Setting& setting) {
      return setting.key.starts_with("power.") && setting.key.ends_with(".refresh_rate");
    }
    bool is_power_profile(const config::Setting& setting) {
      return setting.key.starts_with("power.") && setting.key.ends_with(".power_profile");
    }

    // SYS-06, GPU-04, GPU-05: rows that depend on the sensors and graphics cards of this machine.
    bool is_monitor_choice(const config::Setting& setting) {
      return setting.key == "widget.cpu.value"
          || setting.key == "widget.gpu.value"
          || setting.key == "widget.gpu.device";
    }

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

    // A folder as people read it: ~ for the home folder.
    std::string display_path(const std::string& path) {
      const std::string home = Glib::get_home_dir();
      if (!home.empty() && path.starts_with(home)) {
        return "~" + path.substr(home.size());
      }
      return path;
    }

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
      if (s.as_duration) {
        control->set_format([](int seconds) { return time_format::duration(seconds); });
      }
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
      control->signal_value_changed().connect([this](double value) {
        // An integer setting on a slider (a colour temperature, NL-03) is written whole.
        if (setting_.type == config::Type::Int) {
          write_soon(static_cast<std::int64_t>(std::llround(value)));
        } else {
          write_soon(value);
        }
      });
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
      if (is_power_rate(s) || is_power_profile(s)) {
        // Filled at every refresh, but rebuilt only when the choices changed: an open list
        // stays as it is while the battery level ticks.
        refill_ = [this, control] {
          std::vector<std::pair<std::string, std::string>> offered = offered_choices();
          if (offered == offered_) {
            return;
          }
          std::vector<ui::Dropdown::Item> listed;
          for (const auto& [id, label] : offered) {
            listed.push_back(ui::Dropdown::Item{id, label});
          }
          control->set_items(std::move(listed));
          offered_ = std::move(offered);
        };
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

    case Control::Chips: {
      auto* control = Gtk::make_managed<ui::ChipGroup>();
      std::vector<ui::ChipGroup::Option> options;
      for (const config::Choice& choice : s.choices) {
        options.push_back({choice.value, choice.label});
      }
      control->set_options(options);
      control->signal_changed().connect([this](const std::vector<std::string>& ids) {
        write(config::StringList(ids.begin(), ids.end()));
      });
      show_ = [control](const Value& value) { control->set_selected(std::get<config::StringList>(value)); };
      control_ = control;
      break;
    }

    case Control::FolderField:
    case Control::FileField: {
      const bool folder = s.control == Control::FolderField;
      auto* control = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
      auto* field = Gtk::make_managed<ui::TextField>();
      field->set_size_request(tokens::field_width, -1);
      // An empty folder is the Pictures folder (WALL-02), so that is what it shows; an
      // empty lock-screen image is the desktop wallpaper (LOCK-07).
      field->set_placeholder(
          folder ? Glib::ustring{display_path(wallpaper::pictures_folder().string())} : "Desktop wallpaper"
      );
      field->signal_committed().connect([this](const Glib::ustring& text) { write(text.raw()); });
      auto* browse = Gtk::make_managed<ui::IconButton>(
          folder ? glyphs::glyph("folder-open") : glyphs::glyph("photo"), folder ? "Choose a folder" : "Choose an image"
      );
      browse->signal_clicked().connect([this, folder] {
        if (folder) {
          choose_folder();
        } else {
          choose_file();
        }
      });
      control->append(*field);
      control->append(*browse);
      show_ = [field](const Value& value) { field->set_text(std::get<std::string>(value)); };
      control_ = control;
      break;
    }

    case Control::SoundField: {
      // SND-10: the file, a button that plays it and one that chooses another.
      auto* control = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
      auto* field = Gtk::make_managed<ui::TextField>();
      field->set_size_request(tokens::field_width, -1);
      field->set_placeholder("No sound");
      field->signal_committed().connect([this](const Glib::ustring& text) { store_sound(text.raw()); });
      auto* play = Gtk::make_managed<ui::IconButton>(glyphs::glyph("player-play"), "Play");
      play->signal_clicked().connect([this, field] { play_sound(field->text().raw()); });
      auto* browse = Gtk::make_managed<ui::IconButton>(glyphs::glyph("folder-open"), "Choose a sound file");
      browse->signal_clicked().connect([this] { choose_sound(); });
      control->append(*field);
      control->append(*play);
      control->append(*browse);
      show_ = [field](const Value& value) { field->set_text(std::get<std::string>(value)); };
      sound_field_ = field;
      control_ = control;
      break;
    }

    case Control::Custom:
      // Edited by a bespoke editor (the widget editor), never built as a row.
      break;
    }

    if (control_ != nullptr) {
      set_accessible_label(*control_, s.label);
      if (s.control == Control::Chips) {
        set_detail(*control_); // Too wide for the right end; the reset button stays there.
      } else {
        controls_.append(*control_);
      }
    }
  }

  void SettingRow::choose_folder() {
    auto* window = dynamic_cast<Gtk::Window*>(get_root());
    auto dialog = Gtk::FileDialog::create();
    dialog->set_title(setting_.label);
    dialog->set_modal(true);
    const std::string& current = std::get<std::string>(context_.store.snapshot().get(setting_.key));
    const std::filesystem::path start =
        current.empty() ? wallpaper::pictures_folder() : wallpaper::expand_home(current, Glib::get_home_dir());
    dialog->set_initial_folder(Gio::File::create_for_path(start.string()));
    std::weak_ptr<int> alive = alive_;
    const auto finish = [this, alive, dialog](const Glib::RefPtr<Gio::AsyncResult>& result) {
      try {
        const Glib::RefPtr<Gio::File> folder = dialog->select_folder_finish(result);
        if (!alive.expired() && folder && !folder->get_path().empty()) {
          write(folder->get_path());
        }
      } catch (const Glib::Error&) {
        // Cancelled, or nothing chosen.
      }
    };
    if (window != nullptr) {
      dialog->select_folder(*window, finish);
    } else {
      dialog->select_folder(finish);
    }
  }

  void SettingRow::choose_file() {
    auto* window = dynamic_cast<Gtk::Window*>(get_root());
    auto dialog = Gtk::FileDialog::create();
    dialog->set_title(setting_.label);
    dialog->set_modal(true);
    auto images = Gtk::FileFilter::create();
    images->set_name("Images");
    images->add_pixbuf_formats();
    auto filters = Gio::ListStore<Gtk::FileFilter>::create();
    filters->append(images);
    dialog->set_filters(filters);
    dialog->set_default_filter(images);
    const std::string& current = std::get<std::string>(context_.store.snapshot().get(setting_.key));
    if (!current.empty()) {
      dialog->set_initial_file(
          Gio::File::create_for_path(wallpaper::expand_home(current, Glib::get_home_dir()).string())
      );
    } else {
      dialog->set_initial_folder(Gio::File::create_for_path(wallpaper::pictures_folder().string()));
    }
    std::weak_ptr<int> alive = alive_;
    const auto finish = [this, alive, dialog](const Glib::RefPtr<Gio::AsyncResult>& result) {
      try {
        const Glib::RefPtr<Gio::File> file = dialog->open_finish(result);
        if (!alive.expired() && file && !file->get_path().empty()) {
          write(file->get_path());
        }
      } catch (const Glib::Error&) {
        // Cancelled, or nothing chosen.
      }
    };
    if (window != nullptr) {
      dialog->open(*window, finish);
    } else {
      dialog->open(finish);
    }
  }

  // Stored only once the file is known to be one Shelly can play (SND-11); the reason
  // otherwise shows on the field, which keeps what was entered.
  void SettingRow::store_sound(std::string value) {
    const auto first = value.find_first_not_of(' ');
    const auto last = value.find_last_not_of(' ');
    value = first == std::string::npos ? std::string{} : value.substr(first, last - first + 1);
    if (value == context_.store.snapshot().get_string(setting_.key)) {
      return;
    }
    if (value.empty()) {
      write(std::string{}); // No sound.
      return;
    }
    const std::optional<std::filesystem::path> file = sound::resolve(value, paths::data_dir(), Glib::get_home_dir());
    if (!file) {
      sound_field_->set_error("Not a sound file.");
      return;
    }
    std::weak_ptr<int> alive = alive_;
    context_.sounds.check(*file, [this, alive, value](std::string error) {
      if (alive.expired()) {
        return;
      }
      if (!error.empty()) {
        sound_field_->set_error(reason_for_people(std::move(error)));
        return;
      }
      write(value);
    });
  }

  void SettingRow::play_sound(const std::string& value) {
    const std::optional<std::filesystem::path> file = sound::resolve(value, paths::data_dir(), Glib::get_home_dir());
    if (!file) {
      return; // No sound.
    }
    std::weak_ptr<int> alive = alive_;
    context_.sounds.play(*file, [this, alive](services::SoundPlayer::Result result) {
      if (alive.expired()) {
        return;
      }
      if (result == services::SoundPlayer::Result::Unreadable) {
        sound_field_->set_error("Shelly cannot play this file.");
      } else if (result == services::SoundPlayer::Result::NoOutput) {
        sound_field_->set_error("Nothing played: PipeWire is not running, or there is no output.");
      }
    });
  }

  void SettingRow::choose_sound() {
    auto* window = dynamic_cast<Gtk::Window*>(get_root());
    auto dialog = Gtk::FileDialog::create();
    dialog->set_title(setting_.label);
    dialog->set_modal(true);
    auto wav = Gtk::FileFilter::create();
    wav->set_name("WAV audio");
    wav->add_suffix("wav");
    for (const char* type : {"audio/x-wav", "audio/wav", "audio/vnd.wave"}) {
      wav->add_mime_type(type);
    }
    auto filters = Gio::ListStore<Gtk::FileFilter>::create();
    filters->append(wav);
    dialog->set_filters(filters);
    dialog->set_default_filter(wav);
    // Starts at the sound in use, which for one of Shelly's own shows the others too;
    // without one, in the Music folder.
    const std::string home = Glib::get_home_dir();
    const std::optional<std::filesystem::path> current =
        sound::resolve(context_.store.snapshot().get_string(setting_.key), paths::data_dir(), home);
    if (current) {
      dialog->set_initial_file(Gio::File::create_for_path(current->string()));
    } else {
      const std::string music = Glib::get_user_special_dir(Glib::UserDirectory::MUSIC);
      dialog->set_initial_folder(Gio::File::create_for_path(music.empty() ? home : music));
    }
    std::weak_ptr<int> alive = alive_;
    const auto finish = [this, alive, dialog, home](const Glib::RefPtr<Gio::AsyncResult>& result) {
      try {
        const Glib::RefPtr<Gio::File> file = dialog->open_finish(result);
        if (!alive.expired() && file && !file->get_path().empty()) {
          const std::string value = sound::value_for(file->get_path(), paths::data_dir(), home);
          sound_field_->set_text(value); // What a refusal is about.
          store_sound(value);
        }
      } catch (const Glib::Error&) {
        // Cancelled, or nothing chosen.
      }
    };
    if (window != nullptr) {
      dialog->open(*window, finish);
    } else {
      dialog->open(finish);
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
    if (setting_.key.starts_with("lockscreen.")
        || setting_.key.starts_with("power.")
        || setting_.page == config::Page::NightLight
        || is_monitor_choice(setting_)) {
      // LOCK-20, PWR-14, NL-12, SET-15. Not the sound rows: nothing announces PipeWire
      // coming or going, and a refresh would take a path being typed out of its field.
      connections_.push_back(context_.availability.signal_changed().connect(on_change));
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

    // SYS-06, GPU-04, GPU-05: a row this machine leaves no choice in shows what is in effect.
    if (is_monitor_choice(setting_)) {
      if (const std::optional<std::string> in_effect = context_.availability.monitor_shown(setting_.key)) {
        value = *in_effect;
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

  std::vector<std::pair<std::string, std::string>> SettingRow::offered_choices() const {
    const config::Snapshot& snapshot = context_.store.snapshot();
    std::vector<std::pair<std::string, std::string>> out;

    if (is_power_rate(setting_)) {
      // The built-in display's rates (PWR-32). A rate from the file that this display
      // lacks stays in the list, so the row shows what is stored; it is marked once the
      // display's rates are known (PWR-37).
      const std::int64_t stored = snapshot.get_int(setting_.key);
      bool listed = stored == 0;
      out.emplace_back("0", "Don't change");
      for (const power_mode::Rate& rate : context_.availability.panel_rates()) {
        out.emplace_back(std::to_string(rate.hz), std::format("{} Hz", rate.hz));
        listed = listed || rate.hz == stored;
      }
      if (!listed) {
        const bool known = context_.availability.panel_rates_known();
        out.emplace_back(
            std::to_string(stored), known ? std::format("{} Hz (not offered)", stored) : std::format("{} Hz", stored)
        );
      }
      return out;
    }

    // The profiles the daemon offers; all three while it is away, when the row is disabled.
    const std::string& stored = snapshot.get_string(setting_.key);
    const std::vector<std::string>& offered = context_.availability.power_profiles();
    for (const config::Choice& choice : setting_.choices) {
      if (choice.value == power_mode::kUnchanged
          || offered.empty()
          || std::ranges::find(offered, choice.value) != offered.end()) {
        out.emplace_back(choice.value, choice.label);
      } else if (choice.value == stored) {
        out.emplace_back(choice.value, choice.label + " (not offered)");
      }
    }
    return out;
  }

  std::optional<std::string> SettingRow::unavailable_reason() const {
    // APP-06: without the GSettings schema the family still applies to Shelly, but the
    // size has nowhere to go.
    if (setting_.key == kSystemFontSizeKey && !context_.system_font.available()) {
      return "Not available: the GNOME interface settings (org.gnome.desktop.interface) are not installed.";
    }
    // WALL-02, SET-15: only niri shows a backdrop (docs/parity/wallpaper.md, point 15).
    if (setting_.key.starts_with("backdrop.")
        && compositor::detect([](const char* name) -> const char* { return std::getenv(name); })
            != compositor::Kind::Niri) {
      return "Not available: only niri shows a backdrop, in its overview.";
    }
    if (setting_.key.starts_with("lockscreen.")) {
      return context_.availability.lock_reason(setting_.key); // LOCK-20, SET-15
    }
    if (setting_.key.starts_with("power.")) {
      return context_.availability.power_reason(setting_.key); // PWR-14, SET-15
    }
    if (setting_.key.starts_with("sounds.")) {
      return context_.availability.sound_reason(); // SND-17, SET-15
    }
    if (is_monitor_choice(setting_)) {
      return context_.availability.monitor_reason(setting_.key); // SYS-06, GPU-04, GPU-05
    }
    if (setting_.page == config::Page::NightLight) {
      return context_.availability.night_light_reason(); // NL-12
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

    if (refill_) {
      refill_();
    }

    // While a slider value waits for its write, the store still holds an older one.
    if (show_ && !pending_) {
      updating_ = true;
      show_(shown_value());
      updating_ = false;
    }

    reset_.set_visible(snapshot.get(setting_.key) != setting_.fallback);
  }

  void SettingRow::write(config::Value value) {
    // NL-04: dragging one temperature past the other pushes the other along, as the
    // reference's sliders do; both are written.
    if ((setting_.key == kDayTemperatureKey || setting_.key == kNightTemperatureKey)
        && std::holds_alternative<std::int64_t>(value)) {
      const config::Snapshot& snapshot = context_.store.snapshot();
      const night_light::Temperatures current{
          static_cast<int>(snapshot.get_int(kDayTemperatureKey)),
          static_cast<int>(snapshot.get_int(kNightTemperatureKey))
      };
      const bool day = setting_.key == kDayTemperatureKey;
      const night_light::Temperatures next =
          night_light::linked_temperatures(current, day, static_cast<int>(std::get<std::int64_t>(value)));
      const int other = day ? next.night : next.day;
      if (other != (day ? current.night : current.day)) {
        if (!context_.store.set_all({
                {std::string{kDayTemperatureKey}, config::Value{std::int64_t{next.day}}},
                {std::string{kNightTemperatureKey}, config::Value{std::int64_t{next.night}}},
            })) {
          refresh();
        }
        return;
      }
      value = std::int64_t{day ? next.day : next.night};
    }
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
