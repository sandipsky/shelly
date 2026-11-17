#pragma once

#include <cstdint>
#include <filesystem>
#include <giomm/settings.h>
#include <glibmm/refptr.h>
#include <memory>
#include <optional>
#include <sigc++/signal.h>
#include <string>
#include <string_view>

namespace shelly {
  class SerialWorker;
}

// The system UI font (APP-01 to APP-06): GSettings org.gnome.desktop.interface
// font-name, "<family> <size>", which GTK applications read (APP-03). Shelly touches
// nothing else: no Qt configuration, no monospace or document font (D40).
namespace shelly::services {

  struct FontName {
    std::string family;
    double size = 0.0; // Points.

    bool operator==(const FontName&) const = default;
  };

  // "Cantarell 11" -> {"Cantarell", 11}. Nothing when the text does not end in a size.
  [[nodiscard]] std::optional<FontName> parse_font_name(std::string_view text);

  // {"Inter", 11} -> "Inter 11"; a fractional size keeps its fraction: "Inter 10.5".
  [[nodiscard]] std::string format_font_name(const FontName& font);

  // The font-name to write for the configured family and size. An empty family or a
  // size of 0 leaves that part of the system font as it is (Appendix A). Nothing when
  // there is nothing to change: both parts left alone, the result equals `current`, or
  // a part is left alone while the current font cannot be read.
  [[nodiscard]] std::optional<FontName>
  font_to_apply(const std::string& family, std::int64_t size, const std::optional<FontName>& current);

  // Appearance > Font family and Font size as config.toml has them: "" and 0 leave the
  // system's own value alone.
  struct ConfiguredFont {
    std::string family;
    std::int64_t size = 0;

    bool operator==(const ConfiguredFont&) const = default;
  };

  // The configured font the shell last applied, kept in the state directory (D120).
  // Nothing when the file is missing or unreadable, which counts as "nothing applied".
  [[nodiscard]] std::optional<ConfiguredFont> load_applied_font(const std::filesystem::path& file);
  bool save_applied_font(const std::filesystem::path& file, const ConfiguredFont& font);

  // At start-up the shell applies the configured font only when it differs from the
  // one it applied last (D120): a change made while it was stopped takes effect, a font
  // chosen in another tool since then is left alone.
  [[nodiscard]] bool apply_at_start(const ConfiguredFont& configured, const std::optional<ConfiguredFont>& applied);

  // Reads and writes the system UI font. Created by the shell, which applies
  // Appearance > Font family and Font size to it when they change (D98, D120), and by
  // Settings, which shows the system's font while those are left at "as it is" (APP-04).
  class SystemFont {
  public:
    SystemFont();
    ~SystemFont();
    SystemFont(const SystemFont&) = delete;
    SystemFont& operator=(const SystemFont&) = delete;

    // False when the GSettings schema is not installed (APP-06).
    [[nodiscard]] bool available() const { return static_cast<bool>(settings_); }

    // The current system font. Nothing when it is not available or cannot be parsed.
    [[nodiscard]] std::optional<FontName> current() const;

    // Applies the configured values (see font_to_apply). Does nothing when unavailable.
    void apply(const std::string& family, std::int64_t size);

    // The shell's side (D120). `record` is the state file of what was applied last.
    // follow_at_start() applies the configured font only if it changed since; follow()
    // applies a change made now. Both remember what they applied, off the main loop.
    void follow_at_start(const std::filesystem::path& record, const ConfiguredFont& configured);
    void follow(const std::filesystem::path& record, const ConfiguredFont& configured);

    // Emitted when the system font changes, whoever changed it.
    [[nodiscard]] sigc::signal<void()>& signal_changed() { return signal_changed_; }

  private:
    Glib::RefPtr<Gio::Settings> settings_;
    sigc::signal<void()> signal_changed_;
    std::unique_ptr<SerialWorker> worker_; // Writes the record (NFR-01).
  };

} // namespace shelly::services
