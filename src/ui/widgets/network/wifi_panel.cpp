#include "ui/widgets/network/wifi_panel.hpp"

#include "core/tokens.hpp"
#include "ui/components/accessible.hpp"
#include "ui/components/chip.hpp"
#include "ui/components/icon.hpp"

#include <algorithm>
#include <format>
#include <glibmm/main.h>
#include <gtkmm/adjustment.h>

namespace shelly::ui {

  namespace {

    // After a click the connection button waits for the state to flip, or this long, so a
    // second click on stale state cannot fire the opposite action (the reference's lock).
    constexpr unsigned int kActionLockSeconds = 6;

    std::string band_and_signal(const network::State& state) {
      std::vector<std::string> parts;
      if (!state.ipv4.empty()) {
        parts.push_back(state.ipv4);
      }
      if (state.kind == network::Kind::Wireless && state.strength > 0) {
        parts.push_back(std::format("{} %", state.strength));
      }
      if (state.kind == network::Kind::Wireless) {
        if (const std::string band = network::band(state.frequency_mhz); !band.empty()) {
          parts.push_back(band);
        }
      }
      std::string out;
      for (const std::string& part : parts) {
        out += (out.empty() ? "" : "  •  ") + part;
      }
      return out;
    }

    enum class Group { Active, Saved, Available };

    Group group_of(const network::AccessPoint& ap) {
      if (ap.active) {
        return Group::Active;
      }
      return ap.saved ? Group::Saved : Group::Available;
    }

  } // namespace

  // One network in the list. Updated in place while the list keeps its shape, so a scan
  // never moves the row under the pointer.
  struct WifiPanel::NetworkRow {
    network::AccessPoint ap;
    Gtk::ListBoxRow* row = nullptr;
    Icon* signal = nullptr;
    Gtk::Label* percent = nullptr;
  };

  WifiPanel::WifiPanel(services::NetworkService& network)
      : network_(network), alive_(std::make_shared<bool>(true)), connection_card_("Current Connection"),
        connection_row_("Not connected"), connection_button_(glyphs::glyph("plug-off"), "Disconnect"),
        prompt_box_(Gtk::Orientation::VERTICAL, tokens::space_2),
        enterprise_box_(Gtk::Orientation::VERTICAL, tokens::space_2),
        reveal_(glyphs::glyph("eye"), "Show password", IconButton::Size::Small),
        connect_("Connect", Button::Variant::Primary), cancel_("Cancel"), wifi_card_(""),
        wifi_header_(Gtk::Orientation::HORIZONTAL, tokens::space_2), rescan_(glyphs::glyph("refresh"), "Scan again") {
    add_css_class("shelly-popup");
    add_css_class("shelly-wifi-panel");

    // 1. Current connection.
    connection_row_.set_control(connection_button_);
    connection_button_.signal_clicked().connect([this] {
      const network::State& state = network_.state();
      lock_action();
      if (state.connected) {
        network_.disconnect();
      } else if (network_.can_reconnect_wired()) {
        network_.reconnect_wired();
      }
    });
    connection_card_.add(connection_row_);
    add(connection_card_);

    failure_.add_css_class("shelly-error-text");
    failure_.set_xalign(0.0F);
    failure_.set_wrap(true);
    failure_.set_max_width_chars(1);
    add(failure_);

    // 2. The prompt.
    prompt_error_.add_css_class("shelly-error-text");
    prompt_error_.set_xalign(0.0F);
    prompt_error_.set_wrap(true);
    prompt_error_.set_lines(4);
    prompt_error_.set_ellipsize(Pango::EllipsizeMode::END);
    prompt_box_.append(prompt_error_);

    eap_.set_items({{"peap", "PEAP"}, {"ttls", "TTLS"}});
    eap_.set_selected("peap");
    inner_.set_items({{"mschapv2", "MSCHAPv2"}, {"pap", "PAP"}, {"mschap", "MSCHAP"}, {"chap", "CHAP"}});
    inner_.set_selected("mschapv2");
    inner_.set_sensitive(false); // PEAP takes MSCHAPv2 only.
    eap_.signal_changed().connect([this](const std::string& eap) {
      if (eap == "peap") {
        inner_.set_selected("mschapv2");
      }
      inner_.set_sensitive(eap != "peap");
    });
    auto* methods = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    eap_.set_hexpand(true);
    inner_.set_hexpand(true);
    methods->append(eap_);
    methods->append(inner_);
    enterprise_box_.append(*methods);
    identity_.set_placeholder("Identity");
    anonymous_identity_.set_placeholder("Anonymous identity (optional)");
    domain_suffix_.set_placeholder("Server domain suffix (optional)");
    ca_certificate_.set_placeholder("CA certificate path (optional)");
    for (TextField* field : {&identity_, &anonymous_identity_, &domain_suffix_, &ca_certificate_}) {
      enterprise_box_.append(*field);
      field->entry().signal_activate().connect([this] { submit(); });
    }
    prompt_box_.append(enterprise_box_);

    password_.set_placeholder("Password");
    password_.entry().set_visibility(false);
    password_.entry().set_input_purpose(Gtk::InputPurpose::PASSWORD);
    password_.set_hexpand(true);
    password_.entry().signal_activate().connect([this] { submit(); });
    reveal_.signal_clicked().connect([this] {
      revealed_ = !revealed_;
      password_.entry().set_visibility(revealed_);
      reveal_.set_glyph(revealed_ ? glyphs::glyph("eye-off") : glyphs::glyph("eye"));
      reveal_.set_name_text(revealed_ ? "Hide password" : "Show password");
    });
    password_.add_trailing(reveal_); // Inside the field, at its end.
    prompt_box_.append(password_);

    auto* buttons = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    buttons->set_halign(Gtk::Align::END);
    buttons->set_margin_top(tokens::space_2); // 16 below the field, twice the gap between fields.
    buttons->append(cancel_);
    buttons->append(connect_);
    connect_.signal_clicked().connect([this] { submit(); });
    cancel_.signal_clicked().connect([this] {
      if (showing_agent_prompt_) {
        network_.decline_secret();
      }
      close_prompt();
      refresh();
    });
    prompt_box_.append(*buttons);
    prompt_box_.add_css_class("shelly-wifi-prompt");
    prompt_card_.add(prompt_box_);
    prompt_card_.set_visible(false);
    add(prompt_card_);

    // 3. Wi-Fi.
    wifi_title_.set_text("Wi-Fi");
    wifi_title_.add_css_class("shelly-title");
    wifi_title_.set_xalign(0.0F);
    wifi_title_.set_hexpand(true);
    wifi_header_.add_css_class("shelly-wifi-header");
    wifi_header_.append(wifi_title_);
    spinner_.set_valign(Gtk::Align::CENTER);
    wifi_header_.append(spinner_);
    rescan_.signal_clicked().connect([this] { network_.scan(); });
    wifi_header_.append(rescan_);
    switch_.set_valign(Gtk::Align::CENTER);
    set_accessible_label(switch_, "Wi-Fi"); // NFR-06
    switch_.property_active().signal_changed().connect([this] {
      if (updating_switch_) {
        return;
      }
      // The switch shows the requested position and waits for both the reply and the
      // new state (docs/parity/network.md, Wi-Fi card).
      switch_pending_ = true;
      switch_.set_sensitive(false);
      std::weak_ptr<bool> alive = alive_;
      network_.set_wireless_enabled(switch_.get_active(), [this, alive](bool) {
        if (alive.expired()) {
          return;
        }
        switch_pending_ = false;
        refresh();
      });
    });
    wifi_header_.append(switch_);
    wifi_card_.add(wifi_header_);

    list_.add_css_class("shelly-network-list");
    list_.set_selection_mode(Gtk::SelectionMode::NONE);
    list_.set_activate_on_single_click(true);
    list_.signal_row_activated().connect([this](Gtk::ListBoxRow* row) { on_row_activated(row); });
    scroll_.set_child(list_);
    scroll_.set_propagate_natural_height(true);
    scroll_.set_max_content_height(tokens::popup_list_max_height);
    wifi_card_.add(scroll_);
    empty_.add_css_class("shelly-dim");
    empty_.set_xalign(0.0F);
    empty_.add_css_class("shelly-wifi-empty");
    wifi_card_.add(empty_);
    add(wifi_card_);

    connections_.push_back(network_.signal_changed().connect([this] { refresh(); }));
    refresh();
    network_.scan(); // Opening the panel starts a scan, as in the reference.
  }

  WifiPanel::~WifiPanel() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    action_timer_.disconnect();
    network_.set_user_prompt_open(false);
    network_.clear_failure();
    // NET-05: nothing typed outlives the panel. An agent request stays pending and shows
    // again when the panel reopens.
    password_.set_text("");
  }

  void WifiPanel::refresh() {
    refresh_connection();
    refresh_prompt();
    refresh_list();

    if (const std::optional<services::NetworkService::Failure>& failure = network_.failure()) {
      failure_.set_text(
          std::format("Could not connect to {}. {}", network::display_ssid(failure->ssid), failure->text)
      );
      failure_.set_visible(true);
    } else {
      failure_.set_visible(false);
    }
  }

  void WifiPanel::refresh_connection() {
    const network::State& state = network_.state();
    if (!state.available) {
      connection_row_.set_label("Network service unavailable");
      connection_row_.set_description("Install and enable NetworkManager to manage networks from here.");
      connection_button_.set_visible(false);
      return;
    }
    if (state.connected && state.kind == network::Kind::Wireless) {
      connection_row_.set_label(network::display_ssid(state.ssid));
    } else if (state.connected && state.kind == network::Kind::Wired) {
      connection_row_.set_label(state.interface_name.empty() ? "Wired connection" : state.interface_name);
    } else {
      connection_row_.set_label("Not connected");
    }
    connection_row_.set_description(
        state.connected ? band_and_signal(state) : (state.wireless_enabled ? "Wi-Fi is on" : "Wi-Fi is off")
    );

    if (action_locked_ && state.connected != locked_connected_) {
      action_locked_ = false; // The state flipped: the click took effect.
      action_timer_.disconnect();
    }
    if (state.connected) {
      connection_button_.set_glyph(glyphs::glyph("plug-off"));
      connection_button_.set_name_text("Disconnect");
      connection_button_.add_css_class("destructive");
      connection_button_.set_visible(true);
    } else if (network_.can_reconnect_wired()) {
      connection_button_.set_glyph(glyphs::glyph("plug"));
      connection_button_.set_name_text("Reconnect");
      connection_button_.remove_css_class("destructive");
      connection_button_.set_visible(true);
    } else {
      connection_button_.set_visible(action_locked_);
    }
    connection_button_.set_sensitive(!action_locked_);
  }

  void WifiPanel::lock_action() {
    action_locked_ = true;
    locked_connected_ = network_.state().connected;
    action_timer_.disconnect();
    action_timer_ = Glib::signal_timeout().connect_seconds(
        [this] {
          action_locked_ = false;
          refresh_connection();
          return false;
        },
        kActionLockSeconds
    );
    refresh_connection();
  }

  void WifiPanel::refresh_prompt() {
    const std::optional<services::NetworkService::SecretRequest>& request = network_.secret_request();
    if (prompt_for_) {
      showing_agent_prompt_ = false;
    } else if (request) {
      // NetworkManager asks: always the plain form, the profile holds the rest.
      if (!showing_agent_prompt_) {
        showing_agent_prompt_ = true;
        prompt_error_.set_visible(false);
        enterprise_box_.set_visible(false);
        prompt_card_.set_title(
            request->ssid.empty() ? "Enter password"
                                  : std::format("Enter password for {}", network::display_ssid(request->ssid))
        );
        prompt_card_.set_visible(true);
        password_.entry().grab_focus();
      }
    } else if (showing_agent_prompt_) {
      // NetworkManager withdrew the request, or it was answered.
      close_prompt();
    }
  }

  void WifiPanel::open_prompt(const network::AccessPoint& ap) {
    close_prompt();
    prompt_for_ = ap;
    network_.set_user_prompt_open(true);
    const std::string name = network::display_ssid(ap.ssid);
    prompt_card_.set_title(
        ap.enterprise() ? std::format("Sign in to {}", name) : std::format("Enter password for {}", name)
    );
    enterprise_box_.set_visible(ap.enterprise());
    prompt_error_.set_visible(false);
    if (ap.key_management == "wpa-eap-suite-b-192") {
      prompt_error_.set_text(
          "This network requires certificate-based authentication (EAP-TLS), which is not supported yet."
      );
      prompt_error_.set_visible(true);
    }
    prompt_card_.set_visible(true);
    scroll_.get_vadjustment()->set_value(0.0);
    if (ap.enterprise()) {
      identity_.entry().grab_focus();
    } else {
      password_.entry().grab_focus();
    }
    refresh_prompt();
  }

  // Closing the prompt, by either button, forgets everything typed into it (NET-05).
  void WifiPanel::close_prompt() {
    prompt_for_.reset();
    showing_agent_prompt_ = false;
    network_.set_user_prompt_open(false);
    for (TextField* field : {&password_, &identity_, &anonymous_identity_, &domain_suffix_, &ca_certificate_}) {
      field->set_text("");
    }
    revealed_ = false;
    password_.entry().set_visibility(false);
    reveal_.set_glyph(glyphs::glyph("eye"));
    reveal_.set_name_text("Show password");
    eap_.set_selected("peap");
    inner_.set_selected("mschapv2");
    inner_.set_sensitive(false);
    prompt_error_.set_visible(false);
    prompt_card_.set_visible(false);
  }

  void WifiPanel::submit() {
    const std::string password = password_.text().raw();
    if (showing_agent_prompt_) {
      if (password.empty()) {
        return; // Nothing to send yet (docs/parity/network.md, point 15).
      }
      network_.answer_secret(password);
      close_prompt();
      return;
    }
    if (!prompt_for_) {
      return;
    }
    const network::AccessPoint ap = *prompt_for_;
    if (ap.key_management == "wpa-eap-suite-b-192") {
      return;
    }
    if (ap.enterprise()) {
      network::Enterprise form;
      form.eap = eap_.selected();
      form.inner = inner_.selected();
      form.identity = identity_.text().raw();
      form.anonymous_identity = anonymous_identity_.text().raw();
      form.domain_suffix = domain_suffix_.text().raw();
      form.ca_certificate = ca_certificate_.text().raw();
      const std::string problem = network::validate(form, password);
      if (!problem.empty()) {
        // The card stays open so the user can correct it.
        prompt_error_.set_text(problem);
        prompt_error_.set_visible(true);
        return;
      }
      network_.connect_enterprise(ap, form, password);
    } else {
      if (password.empty()) {
        return;
      }
      network_.connect(ap, password);
    }
    close_prompt();
  }

  void WifiPanel::refresh_list() {
    const network::State& state = network_.state();
    spinner_.set_spinning(state.scanning);
    if (!switch_pending_) {
      updating_switch_ = true;
      switch_.set_active(state.wireless_enabled);
      updating_switch_ = false;
      switch_.set_sensitive(state.available);
    }
    rescan_.set_sensitive(state.available && state.wireless_enabled);

    // The shape of the list: which networks, in which group, in which order, and what
    // decides their row. While it holds, rows change in place.
    std::vector<network::AccessPoint> points = network_.access_points();
    std::ranges::stable_sort(points, [](const network::AccessPoint& a, const network::AccessPoint& b) {
      if (group_of(a) != group_of(b)) {
        return group_of(a) < group_of(b);
      }
      return network::panel_before(a, b);
    });
    std::vector<std::string> key;
    for (const network::AccessPoint& ap : points) {
      key.push_back(
          std::format(
              "{}|{}|{}|{}|{}", ap.ssid, static_cast<int>(group_of(ap)), network::signal_level(ap.strength), ap.secured,
              ap.key_management
          )
      );
    }
    const bool shown = state.available && state.wireless_enabled && !state.hotspot && !points.empty();
    if (key != list_key_) {
      list_key_ = key;
      rebuild_list();
    } else {
      for (std::size_t i = 0; i < rows_.size() && i < points.size(); ++i) {
        rows_[i]->ap = points[i];
        rows_[i]->signal->set_glyph(network::signal_glyph(points[i].strength));
        rows_[i]->percent->set_text(std::format("{} %", points[i].strength));
      }
    }
    scroll_.set_visible(shown);

    // Empty states, one line in place of the list.
    if (!state.available) {
      empty_.set_text("Network service unavailable");
    } else if (state.hotspot) {
      empty_.set_text("Wi-Fi is running a hotspot; turning Wi-Fi off stops it");
    } else if (!state.wireless_enabled) {
      empty_.set_text("Wi-Fi is off");
    } else {
      empty_.set_text("No networks in range");
    }
    empty_.set_visible(!shown);
  }

  void WifiPanel::rebuild_list() {
    while (Gtk::Widget* child = list_.get_first_child()) {
      list_.remove(*child);
    }
    rows_.clear();

    std::vector<network::AccessPoint> points = network_.access_points();
    std::ranges::stable_sort(points, [](const network::AccessPoint& a, const network::AccessPoint& b) {
      if (group_of(a) != group_of(b)) {
        return group_of(a) < group_of(b);
      }
      return network::panel_before(a, b);
    });

    std::optional<Group> current_group;
    for (const network::AccessPoint& ap : points) {
      const Group group = group_of(ap);
      if (group != current_group) {
        current_group = group;
        if (group != Group::Active) {
          // A small heading pill before the saved and the available networks.
          auto* heading_row = Gtk::make_managed<Gtk::ListBoxRow>();
          heading_row->set_activatable(false);
          heading_row->set_focusable(false);
          heading_row->add_css_class("heading");
          auto* chip = Gtk::make_managed<Chip>(group == Group::Saved ? "Saved" : "Available");
          chip->set_halign(Gtk::Align::START);
          heading_row->set_child(*chip);
          list_.append(*heading_row);
        }
      }

      auto view = std::make_unique<NetworkRow>();
      view->ap = ap;
      auto* row = Gtk::make_managed<Gtk::ListBoxRow>();
      auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
      view->signal = Gtk::make_managed<Icon>(network::signal_glyph(ap.strength));
      line->append(*view->signal);
      auto* name = Gtk::make_managed<Gtk::Label>(network::display_ssid(ap.ssid));
      name->set_xalign(0.0F);
      name->set_hexpand(true);
      name->set_ellipsize(Pango::EllipsizeMode::END);
      if (ap.active) {
        name->add_css_class("shelly-strong");
      }
      line->append(*name);
      if (ap.secured) {
        auto* lock = Gtk::make_managed<Icon>(glyphs::glyph("lock"), IconSize::Small);
        lock->add_css_class("shelly-dim");
        line->append(*lock);
      }
      view->percent = Gtk::make_managed<Gtk::Label>(std::format("{} %", ap.strength));
      view->percent->add_css_class("shelly-dim");
      view->percent->add_css_class("shelly-numeric");
      view->percent->set_width_chars(5);
      view->percent->set_xalign(1.0F);
      line->append(*view->percent);
      if (ap.active) {
        auto* check = Gtk::make_managed<Icon>(glyphs::glyph("check"));
        check->add_css_class("shelly-accent");
        line->append(*check);
      } else if (ap.saved) {
        auto* forget = Gtk::make_managed<IconButton>(
            glyphs::glyph("trash"), std::format("Forget {}", network::display_ssid(ap.ssid)), IconButton::Size::Small
        );
        const std::string ssid = ap.ssid;
        forget->signal_clicked().connect([this, ssid] { network_.forget(ssid); });
        line->append(*forget);
      }
      row->set_child(*line);
      view->row = row;
      list_.append(*row);
      rows_.push_back(std::move(view));
    }
  }

  void WifiPanel::on_row_activated(Gtk::ListBoxRow* row) {
    const auto found =
        std::ranges::find_if(rows_, [row](const std::unique_ptr<NetworkRow>& view) { return view->row == row; });
    if (found == rows_.end()) {
      return;
    }
    const network::AccessPoint ap = (*found)->ap;
    if (ap.active) {
      return;
    }
    if (ap.needs_credentials() && !ap.saved) {
      open_prompt(ap);
      return;
    }
    network_.connect(ap);
  }

} // namespace shelly::ui
