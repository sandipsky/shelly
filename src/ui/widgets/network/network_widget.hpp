#pragma once

#include "services/network_service.hpp"
#include "ui/bar/bar_widget.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/spinner.hpp"

#include <gtkmm/label.h>
#include <memory>

namespace shelly::ui::bar {

  // The Network widget (NET-01 to NET-05; docs/parity/network.md): a glyph for the
  // connection (Wi-Fi with its signal level, Ethernet, nothing), with an optional label.
  //
  //   left click    the Wi-Fi panel near the widget (NET-03)
  //   right click   the reference's network-toggle (D57)
  //
  // Without NetworkManager or without a Wi-Fi device it stays the indicator; the click
  // does nothing and the tooltip says why (NET-04). The label is the network's name or
  // "Ethernet", never on a vertical bar (NET-01, NET-02).
  class NetworkWidget final : public BarWidget {
  public:
    explicit NetworkWidget(const Context& context);

    void primary_click() override;
    void secondary_click() override;

  private:
    void refresh();
    void sync_prompt_host();
    void on_secret_requested();
    void open_panel();

    services::NetworkService& network_;
    Icon icon_;
    Spinner spinner_;
    Gtk::Label label_;
    std::unique_ptr<services::NetworkService::PromptHost> prompt_host_;
  };

} // namespace shelly::ui::bar
