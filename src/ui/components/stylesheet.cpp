#include "ui/components/stylesheet.hpp"

#include "core/log.hpp"
#include "core/paths.hpp"

#include <filesystem>
#include <fontconfig/fontconfig.h>
#include <format>
#include <gdkmm/display.h>
#include <giomm/resource.h>
#include <glibmm/bytes.h>
#include <glibmm/miscutils.h>
#include <gtkmm/cssprovider.h>
#include <gtkmm/csssection.h>
#include <gtkmm/icontheme.h>
#include <gtkmm/settings.h>
#include <gtkmm/styleprovider.h>
#include <map>
#include <vector>

namespace shelly::ui {

  namespace {

    constexpr log::Domain kLog{"style"};

    // ARCH-26: Shelly must look the same whatever the user's theme and user CSS say.
    // GTK loads ~/.config/gtk-4.0/gtk.css at the "user" priority (800). Shelly's rules sit
    // above it, but win only for the properties they set: the user's CSS still reached
    // every property and node that Shelly leaves to GTK's theme (D247). So, just above
    // the user's CSS, one provider replays GTK's built-in dark theme after resetting every
    // property of every node: each property is then the theme's, or unset, whatever the
    // user's file says. Shelly's own stylesheet sits above that, and the runtime values
    // (font family, the bar's colours) one step higher, so they win over the static files.
    constexpr guint kThemePriority = GTK_STYLE_PROVIDER_PRIORITY_USER + 1;
    constexpr guint kStaticPriority = GTK_STYLE_PROVIDER_PRIORITY_USER + 2;
    constexpr guint kRuntimePriority = GTK_STYLE_PROVIDER_PRIORITY_USER + 3;

    // GTK's built-in theme in its dark variant (D9), and where its relative URLs point.
    constexpr const char* kThemeResource = "/org/gtk/libgtk/theme/Default/Default-dark.css";
    constexpr const char* kThemeDirectory = "resource:///org/gtk/libgtk/theme/Default/";

    // Providers live for the whole process.
    std::vector<Glib::RefPtr<Gtk::CssProvider>>& providers() {
      static std::vector<Glib::RefPtr<Gtk::CssProvider>> instance;
      return instance;
    }

    Glib::RefPtr<Gtk::CssProvider>& runtime_provider() {
      static Glib::RefPtr<Gtk::CssProvider> instance;
      return instance;
    }

    bool load_file(const std::filesystem::path& file) {
      const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default();
      if (!display) {
        kLog.error("no display: cannot load {}", file.string());
        return false;
      }
      if (!std::filesystem::exists(file)) {
        kLog.error(
            "{} is missing. Set {} to the data directory when running from a build tree.", file.string(),
            paths::kDataDirEnv
        );
        return false;
      }

      bool clean = true;
      const Glib::RefPtr<Gtk::CssProvider> provider = Gtk::CssProvider::create();
      provider->signal_parsing_error().connect(
          [&clean, &file](const Glib::RefPtr<const Gtk::CssSection>& section, const Glib::Error& error) {
            clean = false;
            const int line = section ? static_cast<int>(section->get_start_location().get_lines()) + 1 : 0;
            kLog.error("{}:{}: {}", file.string(), line, std::string{error.what()});
          }
      );
      provider->load_from_path(file.string());
      Gtk::StyleProvider::add_provider_for_display(display, provider, kStaticPriority);
      providers().push_back(provider);
      kLog.debug("loaded {}", file.string());
      return clean;
    }

    void replace_all(std::string& text, const std::string& from, const std::string& to) {
      for (std::size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
        text.replace(at, from.size(), to);
      }
    }

    // ARCH-26: the provider that keeps the user's gtk.css out (see kThemePriority).
    bool shield_from_user_css(const Glib::RefPtr<Gdk::Display>& display) {
      Glib::RefPtr<const Glib::Bytes> bytes;
      try {
        bytes = Gio::Resource::lookup_data_global(kThemeResource);
      } catch (const Glib::Error& error) {
        kLog.warning("cannot read GTK's theme ({}); user CSS may change how Shelly looks", error.what());
        return false;
      }
      gsize size = 0;
      const auto* data = static_cast<const char*>(bytes->get_data(size));
      std::string theme(data, size);
      // Loaded from a string, its URLs would resolve against nothing.
      for (const char* quote : {"\"", "'", ""}) {
        replace_all(
            theme, std::string{"url("} + quote + "assets/", std::string{"url("} + quote + kThemeDirectory + "assets/"
        );
      }

      int errors = 0;
      const Glib::RefPtr<Gtk::CssProvider> provider = Gtk::CssProvider::create();
      provider->signal_parsing_error().connect(
          [&errors](const Glib::RefPtr<const Gtk::CssSection>&, const Glib::Error&) { ++errors; }
      );
      provider->load_from_string(std::string{"* { all: unset; }"} + '\n' + theme);
      if (errors > 0) {
        kLog.debug("GTK's theme replayed with {} parsing problems", errors);
      }
      Gtk::StyleProvider::add_provider_for_display(display, provider, kThemePriority);
      providers().push_back(provider);
      return true;
    }

    // A CSS string literal.
    std::string css_string(const std::string& text) {
      std::string out = "\"";
      for (const char c : text) {
        if (c == '"' || c == '\\') {
          out.push_back('\\');
        }
        if (c != '\n' && c != '\r') {
          out.push_back(c);
        }
      }
      out.push_back('"');
      return out;
    }

  } // namespace

  void prepare_environment() {
    // GTK_THEME overrides the gtk-theme-name setting, which install_stylesheet() relies on.
    Glib::unsetenv("GTK_THEME");

    // DS-30: the icon font is private to Shelly, never installed system-wide. Adding it
    // to fontconfig's application font set makes it visible to Pango in this process only.
    const std::filesystem::path font = paths::icon_font_file();
    if (!std::filesystem::exists(font)) {
      kLog.error(
          "{} is missing; icons will not render. Set {} to the data directory when running from a build tree.",
          font.string(), paths::kDataDirEnv
      );
      return;
    }
    if (FcConfigAppFontAddFile(FcConfigGetCurrent(), reinterpret_cast<const FcChar8*>(font.c_str())) == FcFalse) {
      kLog.error("fontconfig refused {}; icons will not render", font.string());
      return;
    }
    kLog.debug("registered icon font {}", font.string());
  }

  bool install_stylesheet() {
    // ARCH-26: GTK's built-in theme as the base, in its dark variant, whatever is configured.
    if (const Glib::RefPtr<Gtk::Settings> settings = Gtk::Settings::get_default()) {
      settings->property_gtk_theme_name() = "Default";
      settings->property_gtk_application_prefer_dark_theme() = true;
    }

    // Uninstalled, the application icon is staged inside the data directory.
    const std::filesystem::path icons = paths::icons_dir();
    if (std::filesystem::exists(icons)) {
      if (const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default()) {
        Gtk::IconTheme::get_for_display(display)->add_search_path(icons.string());
      }
    }

    if (const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default()) {
      shield_from_user_css(display);
    }
    const bool tokens = load_file(paths::css_dir() / "tokens.css");
    const bool components = load_file(paths::css_dir() / "components.css");
    return tokens && components;
  }

  bool add_stylesheet(const std::string& file_name) { return load_file(paths::css_dir() / file_name); }

  void set_runtime_css(const std::string& name, const std::string& css) {
    // Fragments by name, so each owner replaces only its own rules.
    static std::map<std::string, std::string> fragments;
    const auto found = fragments.find(name);
    if (found != fragments.end() && found->second == css) {
      return;
    }
    fragments[name] = css;

    const Glib::RefPtr<Gdk::Display> display = Gdk::Display::get_default();
    if (!display) {
      return;
    }
    Glib::RefPtr<Gtk::CssProvider>& provider = runtime_provider();
    if (!provider) {
      provider = Gtk::CssProvider::create();
      provider->signal_parsing_error().connect([](const Glib::RefPtr<const Gtk::CssSection>&,
                                                  const Glib::Error& error) {
        kLog.error("runtime stylesheet: {}", std::string{error.what()});
      });
      Gtk::StyleProvider::add_provider_for_display(display, provider, kRuntimePriority);
    }
    std::string all;
    for (const auto& [fragment_name, text] : fragments) {
      all += text;
      all += '\n';
    }
    provider->load_from_string(all);
  }

  void set_font_family(const std::string& family) {
    // No rule at all when empty: the windows then inherit GTK's font, which is the system font.
    set_runtime_css(
        "font-family",
        family.empty() ? std::string{} : std::format(".{} {{ font-family: {}; }}", kRootClass, css_string(family))
    );
  }

} // namespace shelly::ui
