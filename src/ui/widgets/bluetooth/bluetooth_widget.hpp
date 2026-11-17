#pragma once

#include "services/bluetooth_service.hpp"
#include "ui/bar/bar_widget.hpp"
#include "ui/components/icon.hpp"

#include <gtkmm/label.h>
#include <memory>

namespace shelly::ui::bar {

  // The Bluetooth widget (BTW-01, BTW-02; docs/parity/bluetooth.md): off, on, or
  // connected to something, with an optional label naming the connected device.
  //
  //   left click    the Bluetooth panel near the widget (BTW-02)
  //   right click   Bluetooth on or off, as the reference's bluetooth-toggle
  //
  // Without an adapter it takes no space (WGT-03). A pairing request opens the panel
  // when it is closed: BlueZ gives up on an unanswered one after a few seconds.
  class BluetoothWidget final : public BarWidget {
  public:
    explicit BluetoothWidget(const Context& context);

    void primary_click() override;
    void secondary_click() override;

  private:
    void refresh();
    void sync_prompt_host();
    void on_pairing_requested();
    void open_panel();

    services::BluetoothService& bluetooth_;
    Icon icon_;
    Gtk::Label label_;
    std::unique_ptr<services::BluetoothService::PromptHost> prompt_host_;
  };

} // namespace shelly::ui::bar
