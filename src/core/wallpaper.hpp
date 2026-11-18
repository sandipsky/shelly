#pragma once

// The wallpaper's pure logic (WALL-01 to WALL-08; docs/parity/wallpaper.md): fill modes,
// span and texture coverage, the halving of oversized images, the transition effects and
// their random parameters, the per-output switching state machine, the slideshow's picks,
// and the file that remembers the chosen wallpapers.
//
// Ported from Noctalia (src/shell/wallpaper/wallpaper.cpp, wallpaper_geometry.cpp,
// wallpaper_shuffle_state.cpp; lib/render/core/shared_texture_cache.cpp;
// lib/util/string_utils.h). Copyright (c) 2026 noctalia-dev, MIT licence (REF-21).
//
// No GTK, no GL, no I/O except where a function says it blocks (call those from a worker,
// NFR-01).

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace shelly::wallpaper {

  // ---- Fill modes -----------------------------------------------------------------------------

  // In the reference's order, which is also the value its shaders compare against.
  enum class FillMode { Center = 0, Crop = 1, Fit = 2, Stretch = 3, Repeat = 4, Span = 5 };

  [[nodiscard]] std::optional<FillMode> fill_mode_from(std::string_view name);

  // ---- Transitions ------------------------------------------------------------------------------

  enum class Transition { Fade, Wipe, Disc, Stripes, Zoom, Honeycomb, Vortex, Pixel, Diamond, Golden, Melt, Crt };

  struct TransitionInfo {
    Transition transition;
    std::string_view name;  // As config.toml spells it.
    std::string_view label; // As Settings shows it.
  };

  inline constexpr std::array<TransitionInfo, 12> kTransitions = {{
      {Transition::Fade, "fade", "Fade"},
      {Transition::Wipe, "wipe", "Wipe"},
      {Transition::Disc, "disc", "Disc"},
      {Transition::Stripes, "stripes", "Stripes"},
      {Transition::Zoom, "zoom", "Zoom"},
      {Transition::Honeycomb, "honeycomb", "Honeycomb"},
      {Transition::Vortex, "vortex", "Vortex"},
      {Transition::Pixel, "pixel", "Pixel"},
      {Transition::Diamond, "diamond", "Diamond"},
      {Transition::Golden, "golden", "Golden"},
      {Transition::Melt, "melt", "Melt"},
      {Transition::Crt, "crt", "CRT"},
  }};

  [[nodiscard]] std::optional<Transition> transition_from(std::string_view name);
  [[nodiscard]] std::string_view transition_name(Transition transition);
  // The effects a `transition` list names, in its order; unknown names are skipped.
  [[nodiscard]] std::vector<Transition> transitions_from(const std::vector<std::string>& names);

  // The uniforms of one transition. Which ones an effect reads depends on the effect.
  struct TransitionParams {
    float direction = 0.0F; // Wipe: 0 right-to-left, 1 left-to-right, 2 bottom-to-top, 3 top-to-bottom.
    float smoothness = 0.3F;
    float center_x = 0.5F;
    float center_y = 0.5F;
    float aspect_ratio = 1.777F;
    float stripe_count = 0.0F;
    float angle = 0.0F; // Degrees.
    float cell_size = 0.0F;

    bool operator==(const TransitionParams&) const = default;
  };

  // A uniformly distributed number in [low, high). Injected so tests are repeatable.
  using Uniform = std::function<float(float low, float high)>;

  // The reference's randomizeParams(): each effect's random centre, angle, cell size, stripe
  // count or direction, plus the edge smoothness and the output's aspect ratio.
  [[nodiscard]] TransitionParams
  randomize_params(Transition transition, float smoothness, float aspect_ratio, const Uniform& uniform);

  // One effect from a non-empty pool, at random.
  [[nodiscard]] Transition pick_transition(const std::vector<Transition>& pool, const Uniform& uniform);

  // The progress a transition shows at `time` (0 to 1, linear): ease-in-out cubic, as the
  // reference.
  [[nodiscard]] float progress_at(float time);

  // ---- Output geometry ------------------------------------------------------------------------

  struct OutputGeometry {
    std::string connector;
    int x = 0; // Logical position and size, as the compositor lays the outputs out.
    int y = 0;
    int width = 0;
    int height = 0;
    double scale = 1.0; // Physical pixels per logical pixel; may be fractional.

    bool operator==(const OutputGeometry&) const = default;
  };

  // Where one output sits in the bounding box of all outputs, for `span` (geo.cpp). All
  // zero (not valid) without usable geometry for the output; the shader then crops.
  struct Span {
    float offset_x = 0.0F;
    float offset_y = 0.0F;
    float monitor_width = 0.0F;
    float monitor_height = 0.0F;
    float total_width = 0.0F;
    float total_height = 0.0F;

    [[nodiscard]] bool valid() const { return total_width > 0.0F && total_height > 0.0F; }
    bool operator==(const Span&) const = default;
  };

  [[nodiscard]] Span compute_span(const std::vector<OutputGeometry>& outputs, std::string_view connector);

  // The physical size an image must still cover after halving; empty means keep it whole
  // (center and repeat show source pixels 1:1).
  struct Coverage {
    int width = 0;
    int height = 0;

    [[nodiscard]] bool empty() const { return width <= 0 || height <= 0; }
    bool operator==(const Coverage&) const = default;
  };

  [[nodiscard]] Coverage
  texture_coverage(const std::vector<OutputGeometry>& outputs, std::string_view connector, FillMode mode);

  // How many 2× halvings keep an image of this size at least `coverage` on both axes.
  [[nodiscard]] int reduction_level(int width, int height, Coverage coverage);

  // One mip step of 4-channel pixels, in place: each output pixel averages a 2 × 2 block,
  // an odd last row or column is dropped. `stride` is the source's bytes per row.
  void halve_in_place(std::vector<std::uint8_t>& pixels, int& width, int& height, int& stride);

  // Where the image lands on an output `output_width` × `output_height` logical pixels, for
  // the renderer without GL, in the same terms as the reference's sampling shader. For
  // repeat it is the first tile, at the origin.
  struct Placement {
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;

    bool operator==(const Placement&) const = default;
  };

  [[nodiscard]] Placement placement(
      FillMode mode, double output_width, double output_height, double image_width, double image_height,
      const Span& span
  );

  // ---- Switching (wp.cpp: loadWallpaper, beginWallpaperChange, redirectActiveTransition,
  //      finishTransition) ---------------------------------------------------------------------

  // One output's wallpaper: what it shows, what is decoding for it, and the transition
  // between the two. Paths are compared as given. Images are the caller's business; this
  // only says which path is in which role and when the roles change.
  class Changer {
  public:
    enum class Direction { Forward, Reverse };

    // What a decoded image arriving did.
    enum class Arrival {
      Ignored,    // Not the path being loaded: a newer request replaced it.
      Shown,      // Now the current wallpaper, at once. The previous one can go.
      Transition, // The incoming wallpaper of a transition from the current one.
      FadeIn,     // The incoming wallpaper of a transition from nothing (transition on startup).
    };

    // What one step of a transition did.
    struct Step {
      bool finished = false; // The transition ended this step.
      bool promoted = false; // It ended forward: the incoming wallpaper is now current.
      // A path asked for during the transition, to load now.
      std::optional<std::string> load;
    };

    // Asks for `path` ("" for none). Returns the path to decode, if a decode is needed.
    [[nodiscard]] std::optional<std::string> want(const std::string& path);

    // The decode of `path` finished. `animate`: play a transition (an effect is available
    // and motion is allowed). `on_startup`: also animate the very first wallpaper.
    Arrival loaded(const std::string& path, bool animate, bool on_startup);
    // The decode of `path` failed: the current wallpaper stays.
    void failed(const std::string& path);

    // Advances the transition by `elapsed_ms` of a transition lasting `duration_ms`.
    Step advance(double elapsed_ms, double duration_ms);
    // Ends a running transition at once, in its direction.
    Step finish();

    [[nodiscard]] const std::string& current() const { return current_; }
    [[nodiscard]] const std::string& incoming() const { return incoming_; }
    [[nodiscard]] const std::string& loading() const { return loading_; }
    [[nodiscard]] const std::string& queued() const { return queued_; }
    [[nodiscard]] bool transitioning() const { return transitioning_; }
    [[nodiscard]] Direction direction() const { return direction_; }
    [[nodiscard]] float time() const { return time_; }
    // The eased progress the shader mixes with.
    [[nodiscard]] float progress() const { return progress_at(time_); }
    // True between FadeIn and the end of that transition: the current side is nothing.
    [[nodiscard]] bool fading_in() const { return fading_in_; }

  private:
    void start(Direction direction);

    std::string current_;
    std::string incoming_;
    std::string loading_;
    std::string queued_;
    bool transitioning_ = false;
    bool fading_in_ = false;
    Direction direction_ = Direction::Forward;
    float time_ = 0.0F;
  };

  // Whether a monitor selector names an output: its connector exactly, or a whole word of
  // its description, manufacturer or model (the reference's outputMatchesSelector, as
  // [notification] monitors uses it). `description` holds all three, separated by spaces.
  [[nodiscard]] bool selects(std::string_view selector, std::string_view connector, std::string_view description);

  // ---- Folders and picks ----------------------------------------------------------------------

  // The reference's image extensions, case-insensitive (scanner.cpp).
  inline constexpr std::array<std::string_view, 10> kImageExtensions = {
      ".jpg", ".jpeg", ".png", ".webp", ".jxl", ".bmp", ".gif", ".heic", ".heif", ".avif",
  };

  [[nodiscard]] bool is_image_path(const std::filesystem::path& path);

  // Case-insensitive natural order: "image(2)" before "image(10)". <0, 0 or >0 like strcmp.
  [[nodiscard]] int natural_compare(std::string_view a, std::string_view b);
  [[nodiscard]] inline bool natural_less(std::string_view a, std::string_view b) { return natural_compare(a, b) < 0; }

  // `~` and `~/...` against `home`. Anything else is returned as it is.
  [[nodiscard]] std::filesystem::path expand_home(std::string_view path, const std::filesystem::path& home);

  // The user's Pictures folder: $XDG_PICTURES_DIR when absolute, else xdg-user-dirs, else
  // ~/Pictures. Reads the environment and user-dirs.dirs (GLib caches the latter).
  [[nodiscard]] std::filesystem::path pictures_folder();

  // The image files in `folder`, and with `recursive` in its sub-folders (symlinked folders
  // followed, each real folder once), in natural order of the full path. Blocking.
  [[nodiscard]] std::vector<std::string> list_images(const std::filesystem::path& folder, bool recursive);

  // The alphabetical slideshow: the candidate after `current` (before it for a negative
  // direction) in natural order, wrapping; the first when `current` is not one of them.
  [[nodiscard]] std::string
  pick_alphabetical(std::vector<std::string> candidates, const std::string& current, int direction = 1);

  // The random slideshow without repeats (shuffle.cpp): per scope and folder, the paths
  // already picked are remembered until every candidate has been.
  class ShuffleState {
  public:
    // `unit` is a random number in [0, 1).
    [[nodiscard]] std::string pick(
        const std::string& scope, const std::string& source, const std::vector<std::string>& candidates,
        const std::string& current, float unit
    );

    // The reference's file layout, version 2.
    [[nodiscard]] std::string to_json() const;
    // False, leaving it empty, when the text is not such a file.
    bool from_json(std::string_view text);

    bool operator==(const ShuffleState&) const = default;

  private:
    std::map<std::string, std::map<std::string, std::set<std::string>>> seen_;
  };

  // ---- The chosen wallpapers (WALL-08) --------------------------------------------------------

  // What the picker and the slideshow chose: one path for every output, and paths for
  // single outputs, which win (the reference's default and per-monitor paths).
  struct Selection {
    std::string fallback;                       // For outputs without their own path.
    std::map<std::string, std::string> outputs; // Connector to path.

    // The path for an output; empty when nothing is chosen.
    [[nodiscard]] const std::string& path_for(const std::string& connector) const;

    // The file's text: {"default": "...", "outputs": {"DP-1": "..."}}.
    [[nodiscard]] std::string to_json() const;
    // Nothing when the text is not such a file.
    [[nodiscard]] static std::optional<Selection> from_json(std::string_view text);

    bool operator==(const Selection&) const = default;
  };

} // namespace shelly::wallpaper
