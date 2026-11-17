#pragma once

#include "core/weather.hpp"
#include "services/dbus.hpp"
#include "services/http_client.hpp"

#include <ctime>
#include <filesystem>
#include <memory>
#include <optional>
#include <sigc++/connection.h>
#include <sigc++/signal.h>
#include <string>

using GMainContext = struct _GMainContext;

namespace shelly {
  class SerialWorker;
}

namespace shelly::services {

  // The weather at the chosen place, from Open-Meteo (WX-01 to WX-05;
  // docs/parity/weather.md), ported from the reference's src/system/weather_service.cpp.
  //
  //   - It fetches only while somebody watches (a shown Weather widget) and a location
  //     is set (NFR-02, NFR-05), every 30 minutes, and at once after a resume.
  //   - A failure keeps the last data and retries after 30 s, doubling to 5 minutes.
  //   - The last response is cached in $XDG_CACHE_HOME/shelly/weather.json (CFG-01),
  //     and used at start-up only when it is for the same place.
  //   - A new place drops the old one's data at once; a cleared place deletes the cache.
  class WeatherService {
  public:
    struct Location {
      std::string name;
      double latitude = 0.0;
      double longitude = 0.0;
    };

    // A watcher's registration. Destroying it ends the watch.
    class Watch {
    public:
      ~Watch();
      Watch(const Watch&) = delete;
      Watch& operator=(const Watch&) = delete;

    private:
      friend class WeatherService;
      explicit Watch(WeatherService& service);
      WeatherService& service_;
    };

    explicit WeatherService(std::filesystem::path cache_file);
    ~WeatherService();
    WeatherService(const WeatherService&) = delete;
    WeatherService& operator=(const WeatherService&) = delete;

    // [location] (WX-04). Nothing when no place is set.
    void set_location(std::optional<Location> location);
    [[nodiscard]] const std::optional<Location>& location() const { return location_; }

    [[nodiscard]] std::unique_ptr<Watch> watch();

    [[nodiscard]] const std::optional<weather::Forecast>& forecast() const { return forecast_; }
    // When the data shown was fetched.
    [[nodiscard]] std::optional<std::time_t> fetched_at() const { return fetched_at_; }
    // The data shown is not this cycle's: the last attempt failed, or it is the cache.
    [[nodiscard]] bool stale() const { return failed_ || from_cache_; }
    [[nodiscard]] bool fetching() const { return static_cast<bool>(request_); }
    // The last attempt failed; the reference's text for why.
    [[nodiscard]] const std::string& error() const { return error_; }

    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    [[nodiscard]] bool active() const { return watchers_ > 0 && location_.has_value(); }
    void activate();
    void deactivate();
    void fetch();
    void schedule(unsigned int seconds);
    void load_cache();
    void save_cache(const std::string& body);
    void forget_cache();

    std::filesystem::path cache_file_;
    std::optional<Location> location_;
    int watchers_ = 0;

    HttpClient http_;
    std::unique_ptr<HttpClient::Request> request_;
    std::optional<weather::Forecast> forecast_;
    std::optional<std::time_t> fetched_at_;
    bool failed_ = false;
    bool from_cache_ = false;
    bool cache_tried_ = false;
    std::string error_;
    unsigned int retry_seconds_;
    unsigned int generation_ = 0; // Bumped when the place changes: late answers are dropped.
    sigc::connection timer_;

    dbus::Proxy login_; // logind, for PrepareForSleep: fetch again after a resume.

    sigc::signal<void()> signal_changed_;
    GMainContext* context_;
    std::shared_ptr<bool> alive_;
    std::unique_ptr<SerialWorker> worker_;
  };

} // namespace shelly::services
