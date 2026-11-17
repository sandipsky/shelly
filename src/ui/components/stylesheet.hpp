#pragma once

#include <string>

// Shelly's look, set up once per process and shared by the shell, the Settings app
// and the gallery (DS-01, SET-05).
namespace shelly::ui {

  // Call first thing in main(), before the Gtk::Application exists:
  //   - registers the bundled Tabler font privately with fontconfig (DS-30), which has
  //     to happen before GTK builds its font map;
  //   - detaches the process from the user's GTK theme selection (ARCH-26).
  void prepare_environment();

  // Call in the application's startup handler, once the display is open: loads
  // tokens.css and components.css above the user's own CSS, switches GTK to its
  // built-in theme, and makes Shelly's application icon findable when running
  // uninstalled. Returns false when the stylesheet could not be loaded cleanly; the
  // details are logged.
  bool install_stylesheet();

  // Adds one more stylesheet from the data directory's css/ folder (a surface's own
  // file, or the gallery's). Same return value as install_stylesheet().
  bool add_stylesheet(const std::string& file_name);

  // DS-12: the font family for every Shelly surface. An empty name goes back to the
  // system font. Applies live.
  void set_font_family(const std::string& family);

  // Values that follow settings (the bar's colour and font, the workspace colours)
  // reach the stylesheet as CSS: usually custom properties on a class, which the static
  // stylesheet reads with var(). Each caller owns one named fragment and replaces it
  // whenever its settings change; existing widgets restyle in place (CFG-06, BAR-17).
  void set_runtime_css(const std::string& name, const std::string& css);

  // Style class every top-level Shelly window carries; the stylesheet hangs the
  // surface colour, text colour and font off it.
  inline constexpr const char* kRootClass = "shelly-root";

} // namespace shelly::ui
