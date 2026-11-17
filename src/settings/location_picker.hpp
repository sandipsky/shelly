#pragma once

#include "core/weather.hpp"
#include "services/http_client.hpp"
#include "settings/context.hpp"
#include "ui/components/card.hpp"
#include "ui/components/icon_button.hpp"
#include "ui/components/row.hpp"
#include "ui/components/text_field.hpp"

#include <gtkmm/label.h>
#include <gtkmm/listbox.h>
#include <memory>
#include <sigc++/connection.h>
#include <vector>

namespace shelly::settings {

  // The location search of the Weather sub-page (WX-01; docs/parity/weather.md, Picker
  // behaviour). The place is looked up in Open-Meteo's geocoding (REF-20), only from
  // here and only while the user types (D139):
  //
  //   - a search 400 ms after the last keystroke, or at once on Enter; nothing below two
  //     characters; a new query cancels the one on its way;
  //   - up to ten places, picked by click or keyboard;
  //   - picking writes location.name, latitude and longitude in one write (D13); Clear
  //     removes all three, which hides the Weather widget (WGT-03).
  class LocationPicker : public ui::Card {
  public:
    explicit LocationPicker(Context& context);
    ~LocationPicker() override;
    LocationPicker(const LocationPicker&) = delete;
    LocationPicker& operator=(const LocationPicker&) = delete;

  private:
    void refresh_current();
    void search_soon();
    void search();
    void show_places(const std::vector<weather::Place>& places);
    void show_message(const Glib::ustring& message);
    void pick(const weather::Place& place);

    Context& context_;
    ui::Row current_;
    ui::IconButton clear_;
    ui::TextField query_;
    Gtk::Label message_;
    Gtk::ListBox results_;
    std::vector<weather::Place> places_;

    services::HttpClient http_;
    std::unique_ptr<services::HttpClient::Request> request_;
    sigc::connection debounce_;
    std::vector<sigc::connection> connections_;
  };

} // namespace shelly::settings
