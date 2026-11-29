// Ported from the reference's src/dbus/power/power_profiles_service.cpp.
// Copyright (c) 2026 noctalia-dev, MIT licence (THIRD_PARTY_NOTICES.md).

#include "services/power_profiles_service.hpp"

#include "core/log.hpp"

#include <algorithm>
#include <array>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"power-profiles"};

    constexpr const char* kName = "org.freedesktop.UPower.PowerProfiles";
    constexpr const char* kPath = "/org/freedesktop/UPower/PowerProfiles";

    // The reference's canonical order; any other name is left out.
    constexpr std::array<const char*, 3> kKnown = {"power-saver", "balanced", "performance"};

  } // namespace

  std::string profile_label(const std::string& profile) {
    if (profile == "power-saver") {
      return "Power Saver";
    }
    if (profile == "performance") {
      return "Performance";
    }
    return "Balanced";
  }

  PowerProfilesService::PowerProfilesService() : proxy_(G_BUS_TYPE_SYSTEM, kName, kPath, kName) {
    proxy_.signal_changed().connect([this] { refresh(); });
    proxy_.signal_properties().connect([this](const std::vector<std::string>&) { refresh(); });
  }

  void PowerProfilesService::refresh() {
    std::vector<std::string> profiles;
    std::string active;
    if (proxy_.owned()) {
      active = proxy_.get_string("ActiveProfile");
      // Profiles: aa{sv}; only each entry's "Profile" counts.
      std::vector<std::string> listed;
      if (dbus::Variant list = proxy_.property("Profiles")) {
        GVariantIter iter;
        g_variant_iter_init(&iter, list.get());
        GVariant* entry = nullptr;
        while ((entry = g_variant_iter_next_value(&iter)) != nullptr) {
          listed.push_back(dbus::as_string(dbus::lookup(entry, "Profile").get()));
          g_variant_unref(entry);
        }
      }
      for (const char* known : kKnown) {
        if (std::ranges::find(listed, known) != listed.end()) {
          profiles.emplace_back(known);
        }
      }
    }
    // refresh() first runs when the proxy exists, with or without the daemon behind it.
    const bool first = !settled_;
    settled_ = true;
    if (!first && profiles == profiles_ && active == active_) {
      return;
    }
    profiles_ = std::move(profiles);
    active_ = std::move(active);
    signal_changed_.emit();
  }

  void PowerProfilesService::set_active(const std::string& profile) {
    if (!available() || profile == active_) {
      return;
    }
    active_ = profile;
    signal_changed_.emit();
    proxy_.set("ActiveProfile", g_variant_new_string(profile.c_str()), [this](dbus::Reply reply) {
      if (!reply.ok()) {
        kLog.warning("cannot switch the power profile: {}", reply.error);
      }
      refresh(); // Show what is really in effect.
    });
  }

} // namespace shelly::services
