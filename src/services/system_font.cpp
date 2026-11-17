#include "services/system_font.hpp"

#include "core/log.hpp"
#include "core/serial_worker.hpp"

#include <charconv>
#include <cmath>
#include <format>
#include <giomm/settingsschema.h>
#include <giomm/settingsschemasource.h>
#include <glib.h>
#include <system_error>

namespace shelly::services {

  namespace {

    constexpr log::Domain kLog{"system-font"};

    constexpr const char* kSchema = "org.gnome.desktop.interface";
    constexpr const char* kKey = "font-name";
    constexpr const char* kRecordGroup = "applied";

    std::string_view trim(std::string_view text) {
      const std::size_t first = text.find_first_not_of(" \t");
      if (first == std::string_view::npos) {
        return {};
      }
      const std::size_t last = text.find_last_not_of(" \t");
      return text.substr(first, last - first + 1);
    }

  } // namespace

  std::optional<FontName> parse_font_name(std::string_view text) {
    text = trim(text);
    const std::size_t space = text.find_last_of(" \t");
    if (space == std::string_view::npos) {
      return std::nullopt;
    }

    const std::string_view size_text = text.substr(space + 1);
    double size = 0.0;
    const auto [end, error] = std::from_chars(size_text.data(), size_text.data() + size_text.size(), size);
    if (error != std::errc{} || end != size_text.data() + size_text.size() || !(size > 0.0)) {
      return std::nullopt;
    }

    // Pango also accepts a comma before the size: "DejaVu Sans, 11".
    std::string_view family = trim(text.substr(0, space));
    if (family.ends_with(',')) {
      family = trim(family.substr(0, family.size() - 1));
    }
    if (family.empty()) {
      return std::nullopt;
    }
    return FontName{std::string{family}, size};
  }

  std::string format_font_name(const FontName& font) {
    if (std::nearbyint(font.size) == font.size) {
      return std::format("{} {}", font.family, static_cast<long long>(font.size));
    }
    return std::format("{} {}", font.family, font.size);
  }

  std::optional<FontName>
  font_to_apply(const std::string& family, std::int64_t size, const std::optional<FontName>& current) {
    if (family.empty() && size == 0) {
      return std::nullopt;
    }
    if (!current && (family.empty() || size == 0)) {
      return std::nullopt;
    }
    FontName wanted{
        family.empty() ? current->family : family,
        size == 0 ? current->size : static_cast<double>(size),
    };
    if (current && wanted == *current) {
      return std::nullopt;
    }
    return wanted;
  }

  std::optional<ConfiguredFont> load_applied_font(const std::filesystem::path& file) {
    GKeyFile* keys = g_key_file_new();
    std::optional<ConfiguredFont> out;
    if (g_key_file_load_from_file(keys, file.c_str(), G_KEY_FILE_NONE, nullptr) != 0
        && g_key_file_has_group(keys, kRecordGroup) != 0) {
      ConfiguredFont font;
      if (gchar* family = g_key_file_get_string(keys, kRecordGroup, "family", nullptr)) {
        font.family = family;
        g_free(family);
      }
      font.size = g_key_file_get_int64(keys, kRecordGroup, "size", nullptr);
      out = std::move(font);
    }
    g_key_file_free(keys);
    return out;
  }

  bool save_applied_font(const std::filesystem::path& file, const ConfiguredFont& font) {
    std::error_code fs_error;
    if (std::filesystem::create_directories(file.parent_path(), fs_error)) {
      std::filesystem::permissions(file.parent_path(), std::filesystem::perms::owner_all, fs_error);
    }
    GKeyFile* keys = g_key_file_new();
    g_key_file_set_string(keys, kRecordGroup, "family", font.family.c_str());
    g_key_file_set_int64(keys, kRecordGroup, "size", font.size);
    gsize length = 0;
    gchar* data = g_key_file_to_data(keys, &length, nullptr);
    g_key_file_free(keys);

    GError* error = nullptr;
    const bool ok = g_file_set_contents_full(
                        file.c_str(), data, static_cast<gssize>(length), G_FILE_SET_CONTENTS_CONSISTENT, 0600, &error
                    )
        != 0;
    g_free(data);
    if (!ok) {
      kLog.warning("cannot write {}: {}", file.string(), error != nullptr ? error->message : "unknown error");
    }
    if (error != nullptr) {
      g_error_free(error);
    }
    return ok;
  }

  bool apply_at_start(const ConfiguredFont& configured, const std::optional<ConfiguredFont>& applied) {
    // No record means nothing was applied yet: the same as "leave as it is".
    return configured != applied.value_or(ConfiguredFont{});
  }

  SystemFont::SystemFont() : worker_(std::make_unique<SerialWorker>()) {
    // Gio::Settings aborts the process for a schema that is not installed, so look first.
    const Glib::RefPtr<Gio::SettingsSchemaSource> source = Gio::SettingsSchemaSource::get_default();
    const Glib::RefPtr<Gio::SettingsSchema> schema = source ? source->lookup(kSchema, true) : nullptr;
    if (!schema || !schema->has_key(kKey)) {
      kLog.warning_once(
          "missing", std::format("the GSettings schema {} is not installed; the system font cannot be set", kSchema)
      );
      return;
    }
    settings_ = Gio::Settings::create(kSchema);
    settings_->signal_changed(kKey).connect([this](const Glib::ustring&) { signal_changed_.emit(); });
  }

  // Finishes writing the record before it goes (SerialWorker).
  SystemFont::~SystemFont() = default;

  std::optional<FontName> SystemFont::current() const {
    if (!settings_) {
      return std::nullopt;
    }
    return parse_font_name(settings_->get_string(kKey).raw());
  }

  void SystemFont::apply(const std::string& family, std::int64_t size) {
    if (!settings_) {
      return;
    }
    const std::optional<FontName> font = font_to_apply(family, size, current());
    if (!font) {
      return;
    }
    const std::string value = format_font_name(*font);
    kLog.debug("setting {} {} to \"{}\"", kSchema, kKey, value);
    // GSettings hands the write to its backend (dconf) without waiting for it (NFR-01).
    settings_->set_string(kKey, value);
  }

  void SystemFont::follow_at_start(const std::filesystem::path& record, const ConfiguredFont& configured) {
    if (!settings_) {
      return;
    }
    // A small file read once at start-up, like the config itself.
    if (!apply_at_start(configured, load_applied_font(record))) {
      kLog.debug("the configured font has not changed since it was applied; leaving the system font alone");
      return;
    }
    follow(record, configured);
  }

  void SystemFont::follow(const std::filesystem::path& record, const ConfiguredFont& configured) {
    if (!settings_) {
      return;
    }
    apply(configured.family, configured.size);
    worker_->post([record, configured] { save_applied_font(record, configured); });
  }

} // namespace shelly::services
