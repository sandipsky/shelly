// shelly-gallery: every shared component in every state (DS-52).
//
// Dev-only and never installed. It exists for visual review against the DS-53
// checklist, and it is the quickest way to see a change to tokens.css or
// components.css. Run it from the build tree:
//
//   meson devenv -C build ./src/shelly-gallery

#include "core/config/store.hpp"
#include "core/log.hpp"
#include "core/paths.hpp"
#include "gallery/gallery_window.hpp"
#include "shelly_build_config.hpp"
#include "ui/components/stylesheet.hpp"

#include <cstring>
#include <gtkmm/application.h>
#include <memory>

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--verbose") == 0) {
      shelly::log::set_verbose(true);
    }
  }

  shelly::ui::prepare_environment();

  const auto application = Gtk::Application::create(SHELLY_APP_ID_GALLERY, Gio::Application::Flags::NON_UNIQUE);
  std::unique_ptr<shelly::config::Store> config;

  application->signal_startup().connect([&] {
    const bool clean = shelly::ui::install_stylesheet() && shelly::ui::add_stylesheet("gallery.css");
    if (!clean) {
      shelly::log::write(shelly::log::Level::Error, "gallery", "the stylesheet has errors; see above");
    }

    // The gallery follows Appearance > Font family live, like every Shelly surface (DS-12).
    config = std::make_unique<shelly::config::Store>(shelly::paths::config_file());
    config->load();
    config->watch();
    const auto apply_font = [&config] {
      shelly::ui::set_font_family(config->snapshot().get_string("appearance.font_family"));
    };
    apply_font();
    config->connect("appearance.font_family", apply_font);
  });

  application->signal_activate().connect([&] {
    auto* window = Gtk::make_managed<shelly::gallery::GalleryWindow>();
    application->add_window(*window);
    window->present();
  });

  // GApplication would otherwise try to open "--verbose" as a file.
  return application->run();
}
