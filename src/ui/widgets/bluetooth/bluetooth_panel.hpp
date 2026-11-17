#pragma once

#include "services/bluetooth_service.hpp"
#include "ui/components/button.hpp"
#include "ui/components/card.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/panel.hpp"
#include "ui/components/row.hpp"
#include "ui/components/scroll_area.hpp"
#include "ui/components/spinner.hpp"
#include "ui/components/switch.hpp"
#include "ui/components/text_field.hpp"

#include <gtkmm/label.h>
#include <set>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::ui {

  // The Bluetooth panel (BTW-01, BTW-02; docs/parity/bluetooth.md, Panel): the
  // reference's control-center tab as a panel near the widget.
  //
  //   header       "Bluetooth", a spinner while discovering, rescan, the power switch
  //   pairing      the agent's question, while one is pending
  //   adapter      "Discoverable by nearby devices"
  //   devices      Connected, Paired, Available; each row its type glyph, name, battery
  //                and signal, and its actions; a row opens to show Auto-reconnect and
  //                the address
  //
  // A scan runs only when asked for (as the reference) and stops when the panel closes.
  class BluetoothPanel : public Panel {
  public:
    explicit BluetoothPanel(services::BluetoothService& bluetooth);
    ~BluetoothPanel() override;
    BluetoothPanel(const BluetoothPanel&) = delete;
    BluetoothPanel& operator=(const BluetoothPanel&) = delete;

  private:
    void refresh();
    void refresh_pairing();
    void refresh_devices();
    void rebuild_devices();

    services::BluetoothService& bluetooth_;

    Spinner spinner_;
    IconButton rescan_;
    Switch power_;
    bool updating_ = false;

    Card pairing_card_;
    Gtk::Label pairing_text_;
    Gtk::Label pairing_code_;
    TextField pairing_field_;
    Button accept_;
    Button trust_;
    Button reject_;
    std::string pairing_key_;

    Row discoverable_row_;
    Switch discoverable_;

    ScrollArea scroll_;
    Gtk::Box groups_;
    Gtk::Label empty_;
    std::vector<std::string> device_key_;
    std::vector<std::string> available_order_; // First-listed order: a scan never moves a row.
    std::set<std::string> expanded_;

    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::ui
