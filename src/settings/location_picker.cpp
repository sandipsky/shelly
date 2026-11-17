#include "settings/location_picker.hpp"

#include "core/tokens.hpp"

#include <format>
#include <glibmm/main.h>

namespace shelly::settings {

  namespace {

    constexpr unsigned int kSearchDelayMs = 400;
    constexpr int kMinimumQuery = 2;

  } // namespace

  LocationPicker::LocationPicker(Context& context)
      : ui::Card("Location"), context_(context), current_("Location"),
        clear_(glyphs::glyph("x"), "Clear the location", ui::IconButton::Size::Small), query_(glyphs::glyph("search")) {
    add_css_class("shelly-location-picker");

    current_.set_control(clear_);
    clear_.signal_clicked().connect([this] {
      // All three at once: the shell never acts on half a place (D13).
      context_.store.set_all(
          {{"location.name", std::nullopt}, {"location.latitude", std::nullopt}, {"location.longitude", std::nullopt}}
      );
    });
    add(current_);

    auto* search_box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, tokens::space_2);
    search_box->add_css_class("shelly-location-search");
    query_.set_placeholder("Search for a city");
    query_.signal_changed().connect([this](const Glib::ustring&) { search_soon(); });
    query_.entry().signal_activate().connect([this] {
      debounce_.disconnect();
      search();
    });
    search_box->append(query_);
    message_.add_css_class("shelly-dim");
    message_.set_xalign(0.0F);
    message_.set_visible(false);
    search_box->append(message_);
    results_.add_css_class("shelly-device-list");
    results_.set_selection_mode(Gtk::SelectionMode::NONE);
    results_.set_activate_on_single_click(true);
    results_.signal_row_activated().connect([this](Gtk::ListBoxRow* row) {
      const int index = row->get_index();
      if (index >= 0 && static_cast<std::size_t>(index) < places_.size()) {
        pick(places_[static_cast<std::size_t>(index)]);
      }
    });
    results_.set_visible(false);
    search_box->append(results_);
    // Open-Meteo's terms ask for a credit wherever its data is used (D139).
    auto* credit = Gtk::make_managed<Gtk::Label>("Weather data by Open-Meteo.com, places by GeoNames");
    credit->add_css_class("shelly-caption");
    credit->add_css_class("shelly-dim");
    credit->set_xalign(0.0F);
    credit->set_wrap(true);
    search_box->append(*credit);
    add(*search_box);

    for (const char* key : {"location.name", "location.latitude", "location.longitude"}) {
      connections_.push_back(context_.store.connect(key, [this] { refresh_current(); }));
    }
    refresh_current();
  }

  LocationPicker::~LocationPicker() {
    debounce_.disconnect();
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  void LocationPicker::refresh_current() {
    const config::Snapshot& snapshot = context_.store.snapshot();
    const bool set = snapshot.is_set("location.latitude") && snapshot.is_set("location.longitude");
    if (!set) {
      current_.set_description("Not set. The Weather widget shows once a place is chosen.");
      clear_.set_visible(false);
      return;
    }
    std::string name = snapshot.get_string("location.name");
    if (name.empty()) {
      name = std::format(
          "{:.4f}, {:.4f}", snapshot.get_number("location.latitude"), snapshot.get_number("location.longitude")
      );
    }
    current_.set_description(name);
    clear_.set_visible(true);
  }

  void LocationPicker::search_soon() {
    debounce_.disconnect();
    debounce_ = Glib::signal_timeout().connect(
        [this] {
          search();
          return false;
        },
        kSearchDelayMs
    );
  }

  void LocationPicker::search() {
    const std::string query = query_.text().raw();
    request_.reset(); // A new query cancels the one on its way.
    if (g_utf8_strlen(query.c_str(), -1) < kMinimumQuery) {
      places_.clear();
      results_.set_visible(false);
      message_.set_visible(false);
      return;
    }
    request_ = http_.get(weather::geocoding_url(query), [this](services::HttpClient::Response response) {
      request_.reset();
      if (!response.ok()) {
        show_message("Could not look up places. Check the network connection.");
        return;
      }
      std::string problem;
      const std::optional<std::vector<weather::Place>> places = weather::parse_places(response.body, &problem);
      if (!places) {
        show_message("Could not look up places.");
        return;
      }
      if (places->empty()) {
        show_message("No places found");
        return;
      }
      show_places(*places);
    });
  }

  void LocationPicker::show_message(const Glib::ustring& message) {
    places_.clear();
    results_.set_visible(false);
    message_.set_text(message);
    message_.set_visible(true);
  }

  void LocationPicker::show_places(const std::vector<weather::Place>& places) {
    places_ = places;
    message_.set_visible(false);
    while (Gtk::Widget* child = results_.get_first_child()) {
      results_.remove(*child);
    }
    for (const weather::Place& place : places_) {
      auto* row = Gtk::make_managed<Gtk::ListBoxRow>();
      auto* text = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
      auto* name = Gtk::make_managed<Gtk::Label>(place.name);
      name->set_xalign(0.0F);
      name->set_ellipsize(Pango::EllipsizeMode::END);
      text->append(*name);
      if (!place.detail.empty()) {
        auto* detail = Gtk::make_managed<Gtk::Label>(place.detail);
        detail->add_css_class("shelly-caption");
        detail->add_css_class("shelly-dim");
        detail->set_xalign(0.0F);
        detail->set_ellipsize(Pango::EllipsizeMode::END);
        text->append(*detail);
      }
      row->set_child(*text);
      results_.append(*row);
    }
    results_.set_visible(true);
  }

  void LocationPicker::pick(const weather::Place& place) {
    context_.store.set_all(
        {{"location.name", config::Value{place.label}},
         {"location.latitude", config::Value{place.latitude}},
         {"location.longitude", config::Value{place.longitude}}}
    );
    query_.set_text("");
    places_.clear();
    results_.set_visible(false);
    message_.set_visible(false);
  }

} // namespace shelly::settings
