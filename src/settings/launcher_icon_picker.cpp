#include "settings/launcher_icon_picker.hpp"

#include "core/config/snapshot.hpp"
#include "core/glyphs.hpp"
#include "core/paths.hpp"
#include "core/tokens.hpp"
#include "ui/components/icon.hpp"
#include "ui/components/tooltip.hpp"

#include <algorithm>
#include <filesystem>
#include <gio/gio.h>
#include <giomm/liststore.h>
#include <gtkmm/filedialog.h>
#include <gtkmm/filefilter.h>
#include <gtkmm/image.h>
#include <gtkmm/window.h>

namespace shelly::settings {

  namespace {

    constexpr const char* kIconKey = "widget.launcher.icon";
    constexpr const char* kDisplayKey = "widget.launcher.display";
    constexpr int kColumns = 6;

    struct Curated {
      const char* name;
      glyphs::Glyph glyph;
    };

    // docs/parity/launcher.md, point 8: the reference's default first, then glyphs the
    // reference uses for the launcher elsewhere and a few of the same family.
    constexpr Curated kCurated[] = {
        {"search", glyphs::glyph("search")},           {"rocket", glyphs::glyph("rocket")},
        {"app-window", glyphs::glyph("app-window")},   {"apps", glyphs::glyph("apps")},
        {"layout-grid", glyphs::glyph("layout-grid")}, {"grid-dots", glyphs::glyph("grid-dots")},
        {"category", glyphs::glyph("category")},       {"layout-dashboard", glyphs::glyph("layout-dashboard")},
        {"menu-2", glyphs::glyph("menu-2")},           {"command", glyphs::glyph("command")},
        {"list-search", glyphs::glyph("list-search")}, {"sparkles", glyphs::glyph("sparkles")},
    };

    constexpr std::string_view kFilePrefix = "file:";

    // The SVGs in data/icons/launcher/, by name.
    std::vector<std::filesystem::path> bundled_svgs() {
      std::vector<std::filesystem::path> files;
      std::error_code error;
      for (const auto& entry : std::filesystem::directory_iterator(paths::data_dir() / "icons" / "launcher", error)) {
        if (entry.path().extension() == ".svg") {
          files.push_back(entry.path());
        }
      }
      std::ranges::sort(files);
      return files;
    }

    std::string display_name(const std::filesystem::path& file) {
      std::string stem = file.stem().string();
      constexpr std::string_view kSymbolic = "-symbolic";
      if (stem.ends_with(kSymbolic)) {
        stem.resize(stem.size() - kSymbolic.size());
      }
      return stem;
    }

  } // namespace

  LauncherIconPicker::LauncherIconPicker(Context& context)
      : Gtk::Box(Gtk::Orientation::VERTICAL, tokens::space_2), context_(context),
        file_row_(Gtk::Orientation::HORIZONTAL, tokens::space_2), choose_("Choose SVG file…"),
        reset_(glyphs::glyph("arrow-back-up"), "Use the default glyph", ui::IconButton::Size::Small) {
    add_css_class("shelly-row");
    add_css_class("shelly-settings-icon-picker");

    label_.set_text("Icon");
    label_.add_css_class("shelly-row-label");
    label_.set_xalign(0.0F);
    append(label_);
    description_.set_text("A glyph, an image that comes with Shelly, or an SVG file of your own.");
    description_.add_css_class("shelly-row-description");
    description_.set_xalign(0.0F);
    description_.set_wrap(true);
    append(description_);

    choices_.set_row_spacing(tokens::space_1);
    choices_.set_column_spacing(tokens::space_1);
    choices_.add_css_class("shelly-settings-icon-choices");
    const auto add_choice = [this](const std::string& value, Gtk::Widget& content, const std::string& name) {
      auto* button = Gtk::make_managed<Gtk::ToggleButton>();
      button->add_css_class("shelly-icon-choice");
      button->set_child(content);
      ui::set_tooltip(*button, name);
      gtk_accessible_update_property(GTK_ACCESSIBLE(button->gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, name.c_str(), -1);
      button->signal_toggled().connect([this, value, button] {
        if (updating_ || !button->get_active()) {
          refresh(); // A press on the chosen one keeps it chosen.
          return;
        }
        context_.store.set(kIconKey, config::Value{value});
      });
      const auto index = static_cast<int>(options_.size());
      choices_.attach(*button, index % kColumns, index / kColumns);
      options_.push_back(Choice{value, button});
    };
    for (const Curated& curated : kCurated) {
      // The default glyph is stored as "" so that it follows a later change of default.
      const std::string value = std::string_view{curated.name} == "search" ? std::string{} : std::string{curated.name};
      add_choice(value, *Gtk::make_managed<ui::Icon>(curated.glyph, ui::IconSize::Panel), curated.name);
    }
    for (const std::filesystem::path& file : bundled_svgs()) {
      auto* image = Gtk::make_managed<Gtk::Image>();
      GFile* gfile = g_file_new_for_path(file.c_str());
      GIcon* icon = g_file_icon_new(gfile);
      gtk_image_set_from_gicon(image->gobj(), icon);
      g_object_unref(icon);
      g_object_unref(gfile);
      image->set_pixel_size(tokens::icon_size_panel);
      add_choice("bundled:" + file.stem().string(), *image, display_name(file));
    }
    append(choices_);

    choose_.signal_clicked().connect([this] { choose_file(); });
    file_row_.append(choose_);
    file_.add_css_class("shelly-caption");
    file_.add_css_class("shelly-dim");
    file_.set_ellipsize(Pango::EllipsizeMode::MIDDLE);
    file_.set_hexpand(true);
    file_.set_xalign(0.0F);
    file_row_.append(file_);
    reset_.signal_clicked().connect([this] { context_.store.reset(kIconKey); });
    file_row_.append(reset_);
    append(file_row_);

    connections_.push_back(context_.store.connect(kIconKey, [this] { refresh(); }));
    connections_.push_back(context_.store.connect(kDisplayKey, [this] { refresh(); }));
    refresh();
  }

  LauncherIconPicker::~LauncherIconPicker() {
    for (sigc::connection& connection : connections_) {
      connection.disconnect();
    }
  }

  void LauncherIconPicker::refresh() {
    const config::Snapshot& snapshot = context_.store.snapshot();
    // LW-01: only while Display includes the icon.
    set_visible(snapshot.get_string(kDisplayKey) != "text");
    const std::string value = snapshot.get_string(kIconKey);
    updating_ = true;
    for (const Choice& choice : options_) {
      choice.button->set_active(choice.value == value);
    }
    updating_ = false;
    const bool own_file = value.starts_with(kFilePrefix);
    file_.set_text(
        own_file ? std::filesystem::path{value.substr(kFilePrefix.size())}.filename().string() : std::string{}
    );
    if (own_file) {
      ui::set_tooltip(file_, value.substr(kFilePrefix.size()));
    } else {
      ui::clear_tooltip(file_);
    }
    reset_.set_visible(!value.empty());
  }

  void LauncherIconPicker::choose_file() {
    auto* window = dynamic_cast<Gtk::Window*>(get_root());
    auto dialog = Gtk::FileDialog::create();
    dialog->set_title("Choose an SVG file");
    dialog->set_modal(true);
    auto filter = Gtk::FileFilter::create();
    filter->set_name("SVG images");
    filter->add_suffix("svg");
    filter->add_mime_type("image/svg+xml");
    auto filters = Gio::ListStore<Gtk::FileFilter>::create();
    filters->append(filter);
    dialog->set_filters(filters);
    dialog->set_default_filter(filter);
    const auto finish = [this, dialog](const Glib::RefPtr<Gio::AsyncResult>& result) {
      try {
        const Glib::RefPtr<Gio::File> file = dialog->open_finish(result);
        if (file && !file->get_path().empty()) {
          context_.store.set(kIconKey, config::Value{std::string{kFilePrefix} + file->get_path()});
        }
      } catch (const Glib::Error&) {
        // Cancelled, or nothing chosen.
      }
    };
    if (window != nullptr) {
      dialog->open(*window, finish);
    } else {
      dialog->open(finish);
    }
  }

} // namespace shelly::settings
