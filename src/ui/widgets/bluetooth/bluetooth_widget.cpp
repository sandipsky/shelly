#include "ui/widgets/bluetooth/bluetooth_widget.hpp"

#include "ui/widgets/bluetooth/bluetooth_panel.hpp"

namespace shelly::ui::bar {

  BluetoothWidget::BluetoothWidget(const Context& context)
      : BarWidget(context, "bluetooth"), bluetooth_(context.services.bluetooth),
        icon_(glyphs::glyph("bluetooth"), IconSize::Inherit) {
    add_css_class("shelly-bluetooth");
    icon_.set_halign(Gtk::Align::CENTER);
    append(icon_);
    label_.add_css_class("shelly-bar-text");
    label_.set_ellipsize(Pango::EllipsizeMode::END);
    label_.set_max_width_chars(24);
    append(label_);

    watch("widget.bluetooth.show_label", [this] { refresh(); });
    watch("widget.bluetooth.visible", [this] { sync_prompt_host(); });
    keep(bluetooth_.signal_changed().connect([this] { refresh(); }));
    keep(bluetooth_.signal_pairing_requested().connect([this] { on_pairing_requested(); }));
    sync_prompt_host();
    refresh();
  }

  void BluetoothWidget::refresh() {
    // WGT-03: no adapter, no widget.
    set_available(bluetooth_.available());
    const bluetooth::Adapter& adapter = bluetooth_.adapter();
    icon_.set_glyph(bluetooth::widget_glyph(adapter, bluetooth_.connected_count()));

    // The first connected device's name; never on a vertical bar, as NET-02 (D136).
    std::string name;
    for (const bluetooth::Device& device : bluetooth_.devices()) {
      if (device.connected) {
        name = device.name;
        break;
      }
    }
    label_.set_text(name);
    label_.set_visible(!on_vertical_bar() && settings().get_bool("widget.bluetooth.show_label") && !name.empty());
    set_widget_tooltip(bluetooth::tooltip(adapter, bluetooth_.devices()));
  }

  void BluetoothWidget::sync_prompt_host() {
    if (settings().get_bool("widget.bluetooth.visible")) {
      if (!prompt_host_) {
        prompt_host_ = std::make_unique<services::BluetoothService::PromptHost>(bluetooth_);
      }
    } else {
      prompt_host_.reset();
    }
  }

  // A pairing request opens the panel at the widget on the focused output's bar (D133).
  void BluetoothWidget::on_pairing_requested() {
    if (!prompt_host_ || services().panels.open_id() == "bluetooth") {
      return;
    }
    std::string focused;
    for (const compositor::Workspace& workspace : compositor().workspaces()) {
      if (workspace.focused) {
        focused = workspace.output;
      }
    }
    if (!focused.empty() && focused != context().output) {
      return;
    }
    open_panel();
  }

  void BluetoothWidget::primary_click() { open_panel(); }

  void BluetoothWidget::open_panel() {
    services::BluetoothService& bluetooth = bluetooth_;
    toggle_panel("bluetooth", [&bluetooth] { return Gtk::make_managed<BluetoothPanel>(bluetooth); });
  }

  // The reference's bluetooth-toggle, without an IPC command (SCOPE-01).
  void BluetoothWidget::secondary_click() {
    if (bluetooth_.available()) {
      bluetooth_.set_powered(!bluetooth_.adapter().powered);
    }
  }

} // namespace shelly::ui::bar
