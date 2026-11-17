// Ported from the reference's src/system/weather_service.cpp.
// Copyright (c) 2026 noctalia-dev, MIT licence (THIRD_PARTY_NOTICES.md).

#include "services/weather_service.hpp"

#include "core/log.hpp"
#include "core/main_context.hpp"
#include "core/serial_worker.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <glibmm/main.h>
#include <nlohmann/json.hpp>
#include <sstream>
#include <sys/stat.h>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"weather"};

    // WX-03: every 30 minutes; after a failure 30 s, doubling to 5 minutes.
    constexpr unsigned int kRefreshSeconds = 30 * 60;
    constexpr unsigned int kRetryFirstSeconds = 30;
    constexpr unsigned int kRetryMaxSeconds = 5 * 60;
    constexpr int kCacheVersion = 1;
    // Coordinates closer than this are the same place.
    constexpr double kSamePlace = 1e-6;

    bool same_place(double a_lat, double a_lon, double b_lat, double b_lon) {
      return std::abs(a_lat - b_lat) < kSamePlace && std::abs(a_lon - b_lon) < kSamePlace;
    }

  } // namespace

  WeatherService::Watch::Watch(WeatherService& service) : service_(service) {
    if (service_.watchers_++ == 0) {
      service_.activate();
    }
  }

  WeatherService::Watch::~Watch() {
    if (--service_.watchers_ == 0) {
      service_.deactivate();
    }
  }

  WeatherService::WeatherService(std::filesystem::path cache_file)
      : cache_file_(std::move(cache_file)), retry_seconds_(kRetryFirstSeconds),
        login_(
            G_BUS_TYPE_SYSTEM, "org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager"
        ),
        context_(g_main_context_ref_thread_default()), alive_(std::make_shared<bool>(true)),
        worker_(std::make_unique<SerialWorker>()) {
    // GLib's timers stop during suspend: a 30-minute wait could end long after resume.
    login_.signal_signal().connect([this](const std::string& name, GVariant* parameters) {
      if (name != "PrepareForSleep") {
        return;
      }
      gboolean sleeping = FALSE;
      g_variant_get(parameters, "(b)", &sleeping);
      if (sleeping == FALSE && active()) {
        kLog.debug("resumed; fetching the weather again");
        fetch();
      }
    });
  }

  WeatherService::~WeatherService() {
    timer_.disconnect();
    request_.reset();
    alive_.reset();
    worker_.reset();
    g_main_context_unref(context_);
  }

  std::unique_ptr<WeatherService::Watch> WeatherService::watch() { return std::unique_ptr<Watch>(new Watch(*this)); }

  void WeatherService::set_location(std::optional<Location> location) {
    const bool had = location_.has_value();
    const bool moved = !had
        || !location
        || !same_place(location_->latitude, location_->longitude, location->latitude, location->longitude);
    location_ = std::move(location);
    if (!moved) {
      signal_changed_.emit(); // Only the name changed: the tooltip follows, no request.
      return;
    }
    // A new place, or none: never the old place's weather under the new name.
    ++generation_;
    request_.reset();
    timer_.disconnect();
    forecast_.reset();
    fetched_at_.reset();
    failed_ = false;
    from_cache_ = false;
    error_.clear();
    retry_seconds_ = kRetryFirstSeconds;
    if (had) {
      forget_cache(); // It holds a place the user no longer chose (NFR-05).
    }
    cache_tried_ = false;
    if (active()) {
      activate();
    }
    signal_changed_.emit();
  }

  void WeatherService::activate() {
    if (!active()) {
      return;
    }
    if (!forecast_ && !cache_tried_) {
      load_cache();
    }
    fetch();
  }

  // NFR-02: nobody watches, nothing is fetched.
  void WeatherService::deactivate() {
    timer_.disconnect();
    request_.reset();
  }

  void WeatherService::schedule(unsigned int seconds) {
    timer_.disconnect();
    timer_ = Glib::signal_timeout().connect_seconds(
        [this] {
          fetch();
          return false;
        },
        seconds
    );
  }

  void WeatherService::fetch() {
    if (!active()) {
      return;
    }
    timer_.disconnect();
    const unsigned int generation = generation_;
    request_ = http_.get(
        weather::forecast_url(location_->latitude, location_->longitude),
        [this, generation](HttpClient::Response response) {
          request_.reset();
          if (generation != generation_) {
            return;
          }
          std::string problem;
          std::optional<weather::Forecast> forecast;
          if (response.ok()) {
            forecast = weather::parse_forecast(response.body, &problem);
            if (!forecast) {
              kLog.warning("cannot read Open-Meteo's answer: {}", problem);
            }
          } else {
            kLog.warning_once("fetch", "cannot fetch the weather: " + response.error);
          }
          if (forecast) {
            forecast_ = std::move(forecast);
            fetched_at_ = std::time(nullptr);
            failed_ = false;
            from_cache_ = false;
            error_.clear();
            retry_seconds_ = kRetryFirstSeconds;
            save_cache(response.body);
            schedule(kRefreshSeconds);
          } else {
            // WX-05: keep the last value; try again later.
            failed_ = true;
            error_ = response.ok() ? "Could not parse weather response" : "Weather fetch failed";
            schedule(retry_seconds_);
            retry_seconds_ = std::min(retry_seconds_ * 2, kRetryMaxSeconds);
          }
          signal_changed_.emit();
        }
    );
    signal_changed_.emit();
  }

  // The cache: Open-Meteo's own answer, with the place and the time it was fetched.
  void WeatherService::save_cache(const std::string& body) {
    if (!location_) {
      return;
    }
    const nlohmann::json cache = {
        {"version", kCacheVersion},
        {"latitude", location_->latitude},
        {"longitude", location_->longitude},
        {"fetched_at", static_cast<std::int64_t>(fetched_at_.value_or(0))},
        {"response", body},
    };
    const std::filesystem::path file = cache_file_;
    const std::string text = cache.dump();
    worker_->post([file, text] {
      std::error_code error;
      std::filesystem::create_directories(file.parent_path(), error);
      const std::filesystem::path temporary = file.string() + ".tmp";
      {
        std::ofstream out(temporary, std::ios::trunc);
        out << text;
        if (!out) {
          kLog.warning_once("cache-write", "cannot write the weather cache");
          return;
        }
      }
      // Private to the user: it holds the coordinates (D20).
      ::chmod(temporary.c_str(), S_IRUSR | S_IWUSR);
      std::filesystem::rename(temporary, file, error);
    });
  }

  void WeatherService::load_cache() {
    cache_tried_ = true;
    const std::filesystem::path file = cache_file_;
    const unsigned int generation = generation_;
    std::weak_ptr<bool> alive = alive_;
    GMainContext* context = context_;
    worker_->post([this, file, generation, alive, context] {
      std::ifstream in(file);
      if (!in) {
        return;
      }
      std::ostringstream text;
      text << in.rdbuf();
      post_to_main_context(context, [this, alive, generation, body = text.str()] {
        if (alive.expired() || generation != generation_ || !location_ || forecast_) {
          return;
        }
        const nlohmann::json cache = nlohmann::json::parse(body, nullptr, false);
        if (cache.is_discarded() || !cache.is_object() || cache.value("version", 0) != kCacheVersion) {
          return;
        }
        // Only for the same place (docs/parity/weather.md, point 5).
        if (!same_place(
                cache.value("latitude", 1000.0), cache.value("longitude", 1000.0), location_->latitude,
                location_->longitude
            )) {
          return;
        }
        std::optional<weather::Forecast> forecast = weather::parse_forecast(cache.value("response", std::string{}));
        if (!forecast) {
          return;
        }
        forecast_ = std::move(forecast);
        fetched_at_ = static_cast<std::time_t>(cache.value("fetched_at", std::int64_t{0}));
        from_cache_ = true;
        signal_changed_.emit();
      });
    });
  }

  void WeatherService::forget_cache() {
    const std::filesystem::path file = cache_file_;
    worker_->post([file] {
      std::error_code error;
      std::filesystem::remove(file, error);
    });
  }

} // namespace shelly::services
