#pragma once

#include "services/network_service.hpp"
#include "ui/components/button.hpp"
#include "ui/components/card.hpp"
#include "ui/components/dropdown.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/panel.hpp"
#include "ui/components/row.hpp"
#include "ui/components/scroll_area.hpp"
#include "ui/components/spinner.hpp"
#include "ui/components/switch.hpp"
#include "ui/components/text_field.hpp"

#include <gtkmm/label.h>
#include <gtkmm/listbox.h>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <string>
#include <vector>

namespace shelly::ui {

  // The Wi-Fi panel (NET-03 to NET-05; docs/parity/network.md, Panel): the reference's
  // Network tab, Wi-Fi only, top to bottom:
  //
  //   1. Current connection: name, address and signal, a disconnect or reconnect button.
  //   2. The password prompt, while one is open: for a network the user clicked, or for
  //      NetworkManager's secret agent; 802.1X networks get the sign-in form.
  //   3. Wi-Fi: the radio switch, a rescan button, and the networks in range, the active
  //      one first, then Saved, then Available.
  //
  // Built each time the panel opens, which starts a scan; destroyed when it closes,
  // which forgets anything typed (NET-05).
  class WifiPanel : public Panel {
  public:
    explicit WifiPanel(services::NetworkService& network);
    ~WifiPanel() override;
    WifiPanel(const WifiPanel&) = delete;
    WifiPanel& operator=(const WifiPanel&) = delete;

  private:
    struct NetworkRow;

    void refresh();
    void refresh_connection();
    void refresh_prompt();
    void refresh_list();
    void rebuild_list();
    void on_row_activated(Gtk::ListBoxRow* row);
    void open_prompt(const network::AccessPoint& ap);
    void close_prompt();
    void submit();
    void lock_action();

    services::NetworkService& network_;
    std::shared_ptr<bool> alive_; // For replies that may come back after the panel is gone.

    // 1. Current connection.
    Card connection_card_;
    Row connection_row_;
    IconButton connection_button_;
    bool action_locked_ = false;
    bool locked_connected_ = false;
    sigc::connection action_timer_;

    // The last failed attempt (D54).
    Gtk::Label failure_;

    // 2. Prompt.
    Card prompt_card_;
    Gtk::Box prompt_box_;
    Gtk::Label prompt_error_;
    Gtk::Box enterprise_box_;
    Dropdown eap_;
    Dropdown inner_;
    TextField identity_;
    TextField anonymous_identity_;
    TextField domain_suffix_;
    TextField ca_certificate_;
    Gtk::Box password_line_;
    TextField password_;
    IconButton reveal_;
    Button connect_;
    Button cancel_;
    std::optional<network::AccessPoint> prompt_for_; // A network the user clicked.
    bool showing_agent_prompt_ = false;
    bool revealed_ = false;

    // 3. Wi-Fi.
    Card wifi_card_;
    Gtk::Box wifi_header_;
    Gtk::Label wifi_title_;
    Spinner spinner_;
    IconButton rescan_;
    Switch switch_;
    bool switch_pending_ = false;
    bool updating_switch_ = false;
    ScrollArea scroll_;
    Gtk::ListBox list_;
    Gtk::Label empty_;
    std::vector<std::unique_ptr<NetworkRow>> rows_;
    std::vector<std::string> list_key_;

    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::ui
