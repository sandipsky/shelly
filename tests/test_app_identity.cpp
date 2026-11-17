#include "services/app_identity.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

// AW-04: from a window's app id to its application (docs/parity/active-window.md).

using namespace shelly::services;

namespace {

  AppEntry entry(std::string id, std::string name, std::string icon, std::string wm_class = {}, std::string exec = {}) {
    return AppEntry{std::move(id), std::move(name), std::move(icon), std::move(wm_class), std::move(exec)};
  }

  const std::vector<AppEntry>& catalogue() {
    static const std::vector<AppEntry> entries = {
        entry("org.gnome.Nautilus", "Files", "org.gnome.Nautilus"),
        entry("firefox", "Firefox", "firefox"),
        entry("google-chrome", "Google Chrome", "google-chrome", "Google-chrome"),
        entry("code", "Visual Studio Code", "vscode", "Code"),
        entry("vesktop-bin", "Vesktop", "vesktop"),
        entry("org.kde.dolphin", "Dolphin", "system-file-manager"),
        entry("steam", "Steam", "steam", "", "steam %U"),
        entry("steam_app_570", "Dota 2", "steam_icon_570", "", "steam steam://rungameid/570"),
        entry("foo-editor", "Editor", "foo"),
        entry("bar-editor", "Editor", "bar"),
    };
    return entries;
  }

  std::string name_of(const char* app_id) {
    const AppEntry* found = find_entry(catalogue(), app_id);
    return found != nullptr ? found->id : std::string{"(none)"};
  }

} // namespace

TEST_CASE("Exact and case-insensitive ids", "[apps]") {
  CHECK(name_of("firefox") == "firefox");
  CHECK(name_of("Firefox") == "firefox");
  CHECK(name_of("org.gnome.Nautilus") == "org.gnome.Nautilus");
}

TEST_CASE("StartupWMClass and punctuation", "[apps]") {
  CHECK(name_of("Code") == "code");
  CHECK(name_of("Google-chrome") == "google-chrome");
  CHECK(name_of("google_chrome") == "google-chrome"); // Punctuation is not significant.
}

TEST_CASE("The application's name, and the last part of a reverse-domain id", "[apps]") {
  CHECK(name_of("dolphin") == "org.kde.dolphin");           // By Name=.
  CHECK(name_of("io.github.dolphin") == "org.kde.dolphin"); // By the id's last part.
}

TEST_CASE("Two equally good matches are no match", "[apps]") {
  // Both are called "Editor": picking one would show the wrong icon half the time.
  CHECK(name_of("Editor") == "(none)");
}

TEST_CASE("Steam games", "[apps]") {
  CHECK(name_of("steam_app_570") == "steam_app_570");
  CHECK(name_of("steam_app_999") == "(none)");
}

TEST_CASE("Icon names to try, best first", "[apps]") {
  // The entry's icon, then the app id itself.
  CHECK(icon_candidates(catalogue(), "Code") == std::vector<std::string>{"vscode", "Code"});
  // A -bin desktop file still answers to the plain name.
  CHECK(icon_candidates(catalogue(), "vesktop").front() == "vesktop");
  // Nothing known: the app id is the only guess.
  CHECK(icon_candidates(catalogue(), "unknown-app") == std::vector<std::string>{"unknown-app"});
  CHECK(icon_candidates(catalogue(), "").empty());
}

TEST_CASE("Application names", "[apps]") {
  CHECK(application_name(catalogue(), "org.gnome.Nautilus") == "Files");
  CHECK(application_name(catalogue(), "mystery") == "mystery");
}
