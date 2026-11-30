#pragma once

#include "core/config/schema.hpp"
#include "settings/context.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/row.hpp"
#include "ui/components/text_field.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <string>
#include <utility>
#include <vector>

namespace shelly::settings {

  // One setting as a row (SET-04): its label and description, and the control the
  // schema names for it, bound to the config store.
  //
  //   - A change applies at once (SET-10). Sliders write at most every
  //     kSliderWriteIntervalMs while dragged, and their last value always lands; text
  //     fields write on Enter or when focus leaves.
  //   - Rows "shown only when" another setting has a value hide; rows that depend on
  //     one are disabled with the reason as a tooltip (SET-11).
  //   - A value that differs from the default shows a reset button (SET-12).
  //   - A setting that cannot work on this system is disabled, its description
  //     replaced by the reason (SET-15).
  //   - Changes made elsewhere (the shell, a hand edit) show up at once (CFG-05).
  class SettingRow : public ui::Row {
  public:
    static constexpr unsigned int kSliderWriteIntervalMs = 100;

    SettingRow(Context& context, const config::Setting& setting);
    ~SettingRow() override;

    [[nodiscard]] const config::Setting& setting() const { return setting_; }

    // Puts keyboard focus on the control (not the reset button before it). False when
    // the control cannot take focus (the row is disabled).
    bool focus_control();

  private:
    void build_control();
    // WALL-02: GTK's file dialog in folder mode, as the launcher's SVG choice (point 19).
    void choose_folder();
    void choose_file();
    // SND-10: a sound is stored once it is known to play; chosen from a file dialog; heard.
    void store_sound(std::string value);
    void choose_sound();
    void play_sound(const std::string& value);
    void connect_sources();
    void refresh();
    void write(config::Value value);
    void write_soon(config::Value value);
    void flush();
    [[nodiscard]] config::Value shown_value() const;
    // PWR-32: the choices of a list that depends on the machine, as id and label.
    [[nodiscard]] std::vector<std::pair<std::string, std::string>> offered_choices() const;
    [[nodiscard]] std::optional<std::string> unavailable_reason() const;

    Context& context_;
    const config::Setting& setting_;
    Gtk::Box controls_;
    ui::IconButton reset_;
    Gtk::Widget* control_ = nullptr;
    ui::TextField* sound_field_ = nullptr;           // The field of a sound row (SND-10).
    std::function<void(const config::Value&)> show_; // Puts a value into the control without writing it.
    // PWR-32: fills a list that depends on the machine, and what it last put there.
    std::function<void()> refill_;
    std::vector<std::pair<std::string, std::string>> offered_;
    bool updating_ = false;
    std::vector<sigc::connection> connections_;
    sigc::connection throttle_;
    std::optional<config::Value> pending_; // A slider value waiting for its write.
    // A folder dialog that answers after the row is gone checks this.
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
  };

} // namespace shelly::settings
