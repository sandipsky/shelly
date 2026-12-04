#include "ui/widgets/bluetooth/bluetooth_panel.hpp"

#include "core/tokens.hpp"
#include "ui/components/accessible.hpp"
#include "ui/components/chip.hpp"
#include "ui/components/icon.hpp"

#include <algorithm>
#include <format>
#include <gtkmm/listbox.h>
#include <gtkmm/revealer.h>

namespace shelly::ui {

  namespace {

    // The reference's PIN limit for the Agent1 API, and a six-digit passkey.
    constexpr int kPinMaxLength = 16;
    constexpr int kPasskeyLength = 6;

    std::string group_title(bluetooth::Group group) {
      switch (group) {
      case bluetooth::Group::Connected:
        return "Connected";
      case bluetooth::Group::Paired:
        return "Paired";
      case bluetooth::Group::Available:
        return "Available";
      }
      return {};
    }

  } // namespace

  BluetoothPanel::BluetoothPanel(services::BluetoothService& bluetooth)
      : Panel("Bluetooth"), bluetooth_(bluetooth), rescan_(glyphs::glyph("refresh"), "Scan for devices"),
        accept_("Accept", Button::Variant::Primary), trust_("Trust and allow"), reject_("Reject"),
        discoverable_row_("Discoverable by nearby devices"), groups_(Gtk::Orientation::VERTICAL, tokens::space_3) {
    add_css_class("shelly-popup");
    add_css_class("shelly-bluetooth-panel");

    // Header: spinner, rescan, power.
    add_header_control(spinner_);
    rescan_.signal_clicked().connect([this] { bluetooth_.scan(); });
    add_header_control(rescan_);
    power_.property_active().signal_changed().connect([this] {
      if (!updating_) {
        bluetooth_.set_powered(power_.get_active());
      }
    });
    set_accessible_label(power_, "Bluetooth"); // NFR-06
    add_header_control(power_);

    // The pairing question.
    pairing_text_.set_xalign(0.0F);
    pairing_text_.set_wrap(true);
    pairing_text_.set_max_width_chars(1);
    pairing_text_.add_css_class("shelly-dim");
    pairing_code_.add_css_class("shelly-title");
    pairing_code_.add_css_class("shelly-accent");
    pairing_code_.add_css_class("shelly-numeric");
    pairing_code_.set_xalign(0.0F);
    pairing_field_.set_placeholder("Enter code");
    pairing_field_.entry().signal_activate().connect([this] {
      bluetooth_.accept_pairing(pairing_field_.text().raw());
    });
    auto* question = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, tokens::space_2);
    question->add_css_class("shelly-pairing");
    question->append(pairing_text_);
    question->append(pairing_code_);
    question->append(pairing_field_);
    auto* buttons = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
    buttons->set_halign(Gtk::Align::END);
    buttons->append(reject_);
    buttons->append(trust_);
    buttons->append(accept_);
    question->append(*buttons);
    accept_.signal_clicked().connect([this] { bluetooth_.accept_pairing(pairing_field_.text().raw()); });
    trust_.signal_clicked().connect([this] { bluetooth_.trust_and_accept(); });
    reject_.signal_clicked().connect([this] { bluetooth_.reject_pairing(); });
    pairing_card_.add(*question);
    add(pairing_card_);

    // Discoverable (docs/parity/bluetooth.md, point 4).
    discoverable_.property_active().signal_changed().connect([this] {
      if (!updating_) {
        bluetooth_.set_discoverable(discoverable_.get_active());
      }
    });
    discoverable_row_.set_control(discoverable_);
    auto* adapter_card = Gtk::make_managed<Card>();
    adapter_card->add(discoverable_row_);
    add(*adapter_card);

    scroll_.set_child(groups_);
    scroll_.set_propagate_natural_height(true);
    scroll_.set_max_content_height(tokens::popup_list_max_height);
    add(scroll_);
    empty_.add_css_class("shelly-dim");
    empty_.set_xalign(0.0F);
    empty_.set_wrap(true);
    empty_.set_max_width_chars(1);
    add(empty_);

    connections_.push_back(bluetooth_.signal_changed().connect([this] { refresh(); }));
    refresh();
  }

  BluetoothPanel::~BluetoothPanel() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
    // A scan started here ends with the panel.
    bluetooth_.stop_scan();
    pairing_field_.set_text(""); // A typed PIN never outlives the panel.
  }

  void BluetoothPanel::refresh() {
    const bluetooth::Adapter& adapter = bluetooth_.adapter();
    updating_ = true;
    power_.set_active(adapter.powered);
    discoverable_.set_active(adapter.discoverable);
    updating_ = false;
    power_.set_sensitive(adapter.present);
    rescan_.set_sensitive(adapter.powered);
    spinner_.set_spinning(adapter.present && adapter.powered && adapter.discovering);
    discoverable_row_.set_enabled(adapter.powered);
    refresh_pairing();
    refresh_devices();
  }

  void BluetoothPanel::refresh_pairing() {
    const std::optional<services::BluetoothService::Pairing>& pairing = bluetooth_.pairing();
    pairing_card_.set_visible(pairing.has_value());
    if (!pairing) {
      pairing_key_.clear();
      pairing_field_.set_text("");
      return;
    }
    const std::string key =
        std::format("{}|{}|{}", static_cast<int>(pairing->kind), pairing->device_path, pairing->code);
    if (key == pairing_key_) {
      return;
    }
    pairing_key_ = key;
    pairing_card_.set_title(std::format("Pair {}", pairing->device_name));
    pairing_text_.set_text(bluetooth::prompt_text(pairing->kind, pairing->service));
    pairing_code_.set_text(pairing->code);
    pairing_code_.set_visible(!pairing->code.empty());
    const bool typed = pairing->kind == bluetooth::Request::PinCode || pairing->kind == bluetooth::Request::Passkey;
    pairing_field_.set_text("");
    pairing_field_.set_visible(typed);
    pairing_field_.entry().set_max_length(
        pairing->kind == bluetooth::Request::Passkey ? kPasskeyLength : kPinMaxLength
    );
    pairing_field_.entry().set_input_purpose(
        pairing->kind == bluetooth::Request::Passkey ? Gtk::InputPurpose::DIGITS : Gtk::InputPurpose::FREE_FORM
    );
    // Showing a passkey needs no answer: the card can only be put away.
    const bool display_only = pairing->kind == bluetooth::Request::DisplayPasskey;
    accept_.set_visible(!display_only);
    trust_.set_visible(pairing->kind == bluetooth::Request::Service);
    reject_.set_text(display_only ? "Close" : "Reject");
    if (typed) {
      pairing_field_.entry().grab_focus();
    } else if (!display_only) {
      accept_.grab_focus();
    }
  }

  void BluetoothPanel::refresh_devices() {
    const bluetooth::Adapter& adapter = bluetooth_.adapter();
    const std::vector<bluetooth::Device>& devices = bluetooth_.devices();

    const bool listing = adapter.present && adapter.powered && !devices.empty();
    scroll_.set_visible(listing);
    empty_.set_visible(!listing);
    if (!adapter.present) {
      empty_.set_text("Bluetooth service unavailable");
    } else if (!adapter.powered && adapter.blocked) {
      empty_.set_text("Bluetooth is blocked by the system. Turn it on to clear the block.");
    } else if (!adapter.powered) {
      empty_.set_text("Bluetooth is off");
    } else {
      empty_.set_text("No devices found. Start scanning to discover nearby Bluetooth devices.");
    }
    if (!listing) {
      return;
    }

    std::vector<std::string> key;
    for (const bluetooth::Device& device : devices) {
      key.push_back(
          std::format(
              "{}|{}|{}|{}|{}|{}|{}|{}|{}", device.path, device.name, static_cast<int>(bluetooth::group_of(device)),
              device.trusted, device.connecting, device.battery.value_or(-1),
              device.rssi ? bluetooth::signal_percent(*device.rssi) : -1, static_cast<int>(device.kind), device.address
          )
      );
    }
    if (key != device_key_) {
      device_key_ = key;
      rebuild_devices();
    }
  }

  void BluetoothPanel::rebuild_devices() {
    while (Gtk::Widget* child = groups_.get_first_child()) {
      groups_.remove(*child);
    }

    std::vector<bluetooth::Device> devices = bluetooth_.devices();
    // Available devices keep the place they were first listed in; newcomers follow.
    std::erase_if(available_order_, [&devices](const std::string& path) {
      return std::ranges::none_of(devices, [&path](const bluetooth::Device& device) {
        return device.path == path && bluetooth::group_of(device) == bluetooth::Group::Available;
      });
    });
    std::vector<bluetooth::Device> newcomers;
    for (const bluetooth::Device& device : devices) {
      if (bluetooth::group_of(device) == bluetooth::Group::Available
          && std::ranges::find(available_order_, device.path) == available_order_.end()) {
        newcomers.push_back(device);
      }
    }
    std::ranges::sort(newcomers, bluetooth::panel_before);
    for (const bluetooth::Device& device : newcomers) {
      available_order_.push_back(device.path);
    }
    std::ranges::stable_sort(devices, [this](const bluetooth::Device& a, const bluetooth::Device& b) {
      const bluetooth::Group group_a = bluetooth::group_of(a);
      const bluetooth::Group group_b = bluetooth::group_of(b);
      if (group_a != group_b) {
        return group_a < group_b;
      }
      if (group_a == bluetooth::Group::Available) {
        return std::ranges::find(available_order_, a.path) < std::ranges::find(available_order_, b.path);
      }
      return bluetooth::panel_before(a, b);
    });

    Gtk::ListBox* list = nullptr;
    std::optional<bluetooth::Group> current;
    for (const bluetooth::Device& device : devices) {
      const bluetooth::Group group = bluetooth::group_of(device);
      if (group != current) {
        current = group;
        auto* card = Gtk::make_managed<Card>(group_title(group));
        list = Gtk::make_managed<Gtk::ListBox>();
        list->add_css_class("shelly-device-list");
        list->set_selection_mode(Gtk::SelectionMode::NONE);
        list->set_activate_on_single_click(true);
        card->add(*list);
        groups_.append(*card);
      }

      auto* row = Gtk::make_managed<Gtk::ListBoxRow>();
      auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
      auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, tokens::space_2);
      line->append(*Gtk::make_managed<Icon>(bluetooth::glyph_of(device.kind)));
      auto* name = Gtk::make_managed<Gtk::Label>(device.name);
      name->set_xalign(0.0F);
      name->set_hexpand(true);
      name->set_ellipsize(Pango::EllipsizeMode::END);
      if (device.connected) {
        name->add_css_class("shelly-strong");
      }
      line->append(*name);
      if (device.battery) {
        line->append(*Gtk::make_managed<Chip>(
            std::format("{} %", *device.battery), Chip::Tone::Neutral, glyphs::glyph("battery-2")
        ));
      }
      if (group == bluetooth::Group::Available && device.rssi) {
        line->append(*Gtk::make_managed<Chip>(
            std::format("{} %", bluetooth::signal_percent(*device.rssi)), Chip::Tone::Neutral,
            glyphs::glyph("antenna-bars-5")
        ));
      }

      const std::string path = device.path;
      if (device.connecting) {
        auto* spinner = Gtk::make_managed<Spinner>();
        spinner->set_spinning(true);
        line->append(*spinner);
      } else {
        // The row's one action, in words (D303): a glyph alone was not seen as one. A
        // device not paired yet is paired, trusted and connected by the same Connect.
        auto* action = Gtk::make_managed<Button>(device.connected ? "Disconnect" : "Connect");
        action->set_valign(Gtk::Align::CENTER);
        set_accessible_label(*action, std::format("{} {}", device.connected ? "Disconnect" : "Connect", device.name));
        if (device.connected) {
          action->signal_clicked().connect([this, path] { bluetooth_.disconnect(path); });
        } else if (device.paired) {
          action->signal_clicked().connect([this, path] { bluetooth_.connect(path); });
        } else {
          action->signal_clicked().connect([this, path] { bluetooth_.pair(path); });
        }
        line->append(*action);
      }
      if (device.paired) {
        auto* forget = Gtk::make_managed<IconButton>(glyphs::glyph("trash"), "Forget", IconButton::Size::Small);
        forget->signal_clicked().connect([this, path] { bluetooth_.forget(path); });
        line->append(*forget);
      }
      box->append(*line);

      // The row opens to show Auto-reconnect (Trusted) and the address.
      auto* revealer = Gtk::make_managed<Gtk::Revealer>();
      auto* details = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
      details->add_css_class("shelly-device-details");
      if (device.paired) {
        auto* trusted = Gtk::make_managed<Switch>(device.trusted);
        trusted->property_active().signal_changed().connect([this, path, trusted] {
          bluetooth_.set_trusted(path, trusted->get_active());
        });
        auto* trust_row = Gtk::make_managed<Row>("Auto-reconnect");
        trust_row->set_control(*trusted);
        details->append(*trust_row);
      }
      auto* address_row = Gtk::make_managed<Row>("Address");
      auto* address = Gtk::make_managed<Gtk::Label>(device.address);
      address->add_css_class("shelly-dim");
      address->add_css_class("shelly-numeric");
      address->set_selectable(true);
      address_row->set_control(*address);
      details->append(*address_row);
      revealer->set_child(*details);
      revealer->set_reveal_child(expanded_.contains(path));
      box->append(*revealer);

      row->set_child(*box);
      list->append(*row);
      list->signal_row_activated().connect([this, row, revealer, path](Gtk::ListBoxRow* activated) {
        if (activated != row) {
          return;
        }
        const bool open = !revealer->get_reveal_child();
        revealer->set_reveal_child(open);
        if (open) {
          expanded_.insert(path);
        } else {
          expanded_.erase(path);
        }
      });
    }
  }

} // namespace shelly::ui
