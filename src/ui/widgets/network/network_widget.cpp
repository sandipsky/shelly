#include "ui/widgets/network/network_widget.hpp"

#include "ui/widgets/network/wifi_panel.hpp"

namespace shelly::ui::bar {

  NetworkWidget::NetworkWidget(const Context& context)
      : BarWidget(context, "network"), network_(context.services.network),
        icon_(glyphs::glyph("wifi-off"), IconSize::Inherit), spinner_(IconSize::Inherit) {
    add_css_class("shelly-network");
    icon_.set_halign(Gtk::Align::CENTER);
    spinner_.set_halign(Gtk::Align::CENTER);
    append(icon_);
    append(spinner_);
    label_.add_css_class("shelly-bar-text");
    label_.set_ellipsize(Pango::EllipsizeMode::END);
    label_.set_max_width_chars(24);
    append(label_);

    watch("widget.network.show_label", [this] { refresh(); });
    watch("widget.network.visible", [this] { sync_prompt_host(); });
    keep(network_.signal_changed().connect([this] { refresh(); }));
    keep(network_.signal_secret_requested().connect([this] { on_secret_requested(); }));
    sync_prompt_host();
    refresh();
  }

  void NetworkWidget::refresh() {
    const network::State& state = network_.state();
    bool spinner = false;
    icon_.set_glyph(network::glyph(state, &spinner));
    icon_.set_visible(!spinner);
    spinner_.set_spinning(spinner);

    // NET-02: never on a vertical bar.
    const std::string text = network::label(state);
    const bool show = !on_vertical_bar() && settings().get_bool("widget.network.show_label") && !text.empty();
    label_.set_text(text);
    label_.set_visible(show);

    // NET-04: without NetworkManager or a Wi-Fi device the click does nothing; say why.
    std::string tooltip = network::tooltip(state);
    if (!state.available) {
      tooltip += "\nInstall and enable NetworkManager to manage networks from here.";
    }
    set_widget_tooltip(tooltip);
  }

  // A shown Network widget can bring up NetworkManager's password requests.
  void NetworkWidget::sync_prompt_host() {
    if (settings().get_bool("widget.network.visible")) {
      if (!prompt_host_) {
        prompt_host_ = std::make_unique<services::NetworkService::PromptHost>(network_);
      }
    } else {
      prompt_host_.reset();
    }
  }

  // An agent request opens the panel at the Network widget of the focused output, or of
  // any bar when no output has focus (D133). An open panel shows the prompt itself.
  void NetworkWidget::on_secret_requested() {
    if (!prompt_host_ || services().panels.open_id() == "network") {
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

  void NetworkWidget::primary_click() {
    const network::State& state = network_.state();
    if (!state.available || !state.has_wifi_device) {
      return; // NET-04: the tooltip says why.
    }
    open_panel();
  }

  void NetworkWidget::open_panel() {
    services::NetworkService& network = network_;
    toggle_panel("network", [&network] { return Gtk::make_managed<WifiPanel>(network); });
  }

  // D57: the reference's network-toggle.
  void NetworkWidget::secondary_click() { network_.toggle(); }

} // namespace shelly::ui::bar
