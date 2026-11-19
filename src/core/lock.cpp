#include "core/lock.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <utility>

namespace shelly::lock {

  // ---- Transitions ----------------------------------------------------------------------------

  wallpaper::TransitionParams default_params() {
    // src/shell/render/lockscreen_transition_types.h.
    wallpaper::TransitionParams params;
    params.direction = 0.0F;
    params.center_x = 0.5F;
    params.center_y = 0.5F;
    params.stripe_count = 12.0F;
    params.angle = 30.0F;
    params.cell_size = 0.04F;
    params.smoothness = 0.3F;
    params.aspect_ratio = 1.777F;
    return params;
  }

  std::optional<Effect>
  choose_effect(const std::vector<wallpaper::Transition>& pool, float smoothness, const wallpaper::Uniform& uniform) {
    if (pool.empty()) {
      return std::nullopt;
    }
    const auto count = static_cast<float>(pool.size());
    const std::size_t index =
        std::min(pool.size() - 1, static_cast<std::size_t>(std::floor(std::max(0.0F, uniform(0.0F, count)))));
    Effect effect;
    effect.transition = pool[index];
    effect.params = default_params();
    effect.params.smoothness = smoothness;
    wallpaper::TransitionParams& p = effect.params;
    const auto centre = [&] {
      p.center_x = uniform(0.2F, 0.8F);
      p.center_y = uniform(0.2F, 0.8F);
    };
    switch (effect.transition) {
    case wallpaper::Transition::Wipe:
      p.direction = std::floor(uniform(0.0F, 4.0F));
      break;
    case wallpaper::Transition::Disc:
    case wallpaper::Transition::Vortex:
      centre();
      break;
    case wallpaper::Transition::Stripes:
      p.stripe_count = std::round(uniform(4.0F, 24.0F));
      p.angle = uniform(0.0F, 360.0F);
      break;
    case wallpaper::Transition::Honeycomb:
      p.cell_size = uniform(0.02F, 0.06F);
      centre();
      break;
    case wallpaper::Transition::Pixel:
      p.cell_size = uniform(0.02F, 0.05F);
      centre();
      break;
    case wallpaper::Transition::Diamond:
      p.cell_size = uniform(0.0345F, 0.069F);
      centre();
      break;
    case wallpaper::Transition::Golden:
      centre();
      p.angle = uniform(0.0F, 360.0F);
      break;
    case wallpaper::Transition::Melt:
      p.angle = uniform(0.0F, 360.0F);
      break;
    case wallpaper::Transition::Fade:
    case wallpaper::Transition::Zoom:
    case wallpaper::Transition::Crt:
      break;
    }
    return effect;
  }

  // ---- Steps ---------------------------------------------------------------------------------------

  void Steps::reset() {
    step_ = Step::Cover;
    busy_ = false;
    last_input_ = 0;
  }

  bool Steps::activity(std::int64_t now) {
    last_input_ = now;
    if (step_ == Step::Cover) {
      step_ = Step::SignIn;
      return true;
    }
    return false;
  }

  Steps::Escape Steps::escape(bool field_empty, std::int64_t now) {
    if (step_ == Step::Cover) {
      return Escape::Nothing;
    }
    last_input_ = now;
    if (!field_empty) {
      return Escape::ClearField;
    }
    if (busy_) {
      return Escape::Nothing; // Not while a password is being checked.
    }
    step_ = Step::Cover;
    return Escape::ToCover;
  }

  void Steps::set_busy(bool busy, std::int64_t now) {
    busy_ = busy;
    last_input_ = now;
  }

  std::optional<std::int64_t> Steps::deadline() const {
    if (step_ != Step::SignIn || busy_) {
      return std::nullopt;
    }
    return last_input_ + kSignInIdleMs;
  }

  bool Steps::tick(std::int64_t now) {
    const std::optional<std::int64_t> due = deadline();
    if (!due || now < *due) {
      return false;
    }
    step_ = Step::Cover;
    return true;
  }

  // ---- Status line --------------------------------------------------------------------------------

  StatusLine status_line(const std::string& status, bool status_is_error, bool caps_lock, bool authenticating) {
    if (status_is_error && !status.empty()) {
      return {status, true};
    }
    if (caps_lock) {
      return {std::string{kCapsLockOn}, true};
    }
    if (authenticating && status.empty()) {
      return {std::string{kAuthenticating}, false};
    }
    if (!status.empty()) {
      return {status, false};
    }
    return {std::string{kReadyHint}, false};
  }

  // ---- Session buttons ------------------------------------------------------------------------

  std::vector<std::string>
  session_buttons(const std::vector<std::string>& order, const std::vector<std::string>& hidden) {
    std::vector<std::string> out;
    for (const std::string& id : order) {
      if (id == "lock" || std::ranges::find(hidden, id) != hidden.end() || std::ranges::find(out, id) != out.end()) {
        continue;
      }
      out.push_back(id);
    }
    return out;
  }

  // ---- Monitors ---------------------------------------------------------------------------------

  bool shows_lock_screen(
      const std::vector<std::string>& selectors, const std::vector<Output>& present, const Output& output
  ) {
    if (selectors.empty()) {
      return true;
    }
    const auto selected = [&](const Output& candidate) {
      return std::ranges::any_of(selectors, [&](const std::string& selector) {
        return wallpaper::selects(selector, candidate.connector, candidate.description);
      });
    };
    if (!std::ranges::any_of(present, selected)) {
      return true; // None of the chosen monitors is connected: show it everywhere.
    }
    return selected(output);
  }

  // ---- Captures ----------------------------------------------------------------------------------

  namespace {

    bool packed_2101010(std::uint32_t format) {
      switch (format) {
      case shm::kXrgb2101010:
      case shm::kArgb2101010:
      case shm::kXbgr2101010:
      case shm::kAbgr2101010:
      case shm::kRgbx1010102:
      case shm::kRgba1010102:
      case shm::kBgrx1010102:
      case shm::kBgra1010102:
        return true;
      default:
        return false;
      }
    }

    // One little-endian 10:10:10:2 or 2:10:10:10 pixel to 8-bit RGBA.
    void decode_2101010(const std::uint8_t* px, std::uint32_t format, std::uint8_t* out) {
      const std::uint32_t v = static_cast<std::uint32_t>(px[0])
          | (static_cast<std::uint32_t>(px[1]) << 8U)
          | (static_cast<std::uint32_t>(px[2]) << 16U)
          | (static_cast<std::uint32_t>(px[3]) << 24U);
      std::uint32_t r = 0;
      std::uint32_t g = 0;
      std::uint32_t b = 0;
      std::uint32_t a = 3;
      bool alpha = false;
      switch (format) {
      case shm::kArgb2101010:
        alpha = true;
        [[fallthrough]];
      case shm::kXrgb2101010:
        a = (v >> 30U) & 0x3U;
        r = (v >> 20U) & 0x3FFU;
        g = (v >> 10U) & 0x3FFU;
        b = v & 0x3FFU;
        break;
      case shm::kAbgr2101010:
        alpha = true;
        [[fallthrough]];
      case shm::kXbgr2101010:
        a = (v >> 30U) & 0x3U;
        b = (v >> 20U) & 0x3FFU;
        g = (v >> 10U) & 0x3FFU;
        r = v & 0x3FFU;
        break;
      case shm::kRgba1010102:
        alpha = true;
        [[fallthrough]];
      case shm::kRgbx1010102:
        r = (v >> 22U) & 0x3FFU;
        g = (v >> 12U) & 0x3FFU;
        b = (v >> 2U) & 0x3FFU;
        a = v & 0x3U;
        break;
      case shm::kBgra1010102:
        alpha = true;
        [[fallthrough]];
      case shm::kBgrx1010102:
        b = (v >> 22U) & 0x3FFU;
        g = (v >> 12U) & 0x3FFU;
        r = (v >> 2U) & 0x3FFU;
        a = v & 0x3U;
        break;
      default:
        break;
      }
      out[0] = static_cast<std::uint8_t>(r >> 2U);
      out[1] = static_cast<std::uint8_t>(g >> 2U);
      out[2] = static_cast<std::uint8_t>(b >> 2U);
      out[3] = alpha ? static_cast<std::uint8_t>(a * 0x55U) : 255;
    }

    std::uint8_t* pixel(Image& image, int x, int y) {
      return image.rgba.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) + x) * 4U;
    }

    void flip_horizontal(Image& image) {
      for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width / 2; ++x) {
          std::swap_ranges(pixel(image, x, y), pixel(image, x, y) + 4, pixel(image, image.width - 1 - x, y));
        }
      }
    }

    void flip_vertical(Image& image) {
      const std::size_t row = static_cast<std::size_t>(image.width) * 4U;
      for (int y = 0; y < image.height / 2; ++y) {
        std::swap_ranges(pixel(image, 0, y), pixel(image, 0, y) + row, pixel(image, 0, image.height - 1 - y));
      }
    }

    // Clockwise by 90 or 270 degrees.
    void rotate(Image& image, bool clockwise_90) {
      Image out;
      out.width = image.height;
      out.height = image.width;
      out.rgba.resize(image.rgba.size());
      for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
          const int to_x = clockwise_90 ? image.height - 1 - y : y;
          const int to_y = clockwise_90 ? x : image.width - 1 - x;
          std::memcpy(pixel(out, to_x, to_y), pixel(image, x, y), 4U);
        }
      }
      image = std::move(out);
    }

  } // namespace

  std::optional<Image>
  convert_capture(const std::uint8_t* data, int width, int height, int stride, std::uint32_t format, bool y_inverted) {
    if (data == nullptr || width <= 0 || height <= 0 || stride <= 0) {
      return std::nullopt;
    }
    int bytes_per_pixel = 0;
    if (stride >= width * 4) {
      bytes_per_pixel = 4;
    } else if (stride >= width * 3) {
      bytes_per_pixel = 3;
    } else {
      return std::nullopt;
    }
    const bool packed = bytes_per_pixel == 4 && packed_2101010(format);
    Image image;
    image.width = width;
    image.height = height;
    image.rgba.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4U);
    for (int y = 0; y < height; ++y) {
      const std::uint8_t* row = data + static_cast<std::size_t>(y) * static_cast<std::size_t>(stride);
      std::uint8_t* out = pixel(image, 0, y);
      for (int x = 0; x < width; ++x, out += 4) {
        if (bytes_per_pixel == 3) {
          // Three bytes a pixel arrive as R, G, B whatever the format says (the reference).
          const std::uint8_t* px = row + static_cast<std::size_t>(x) * 3U;
          out[0] = px[0];
          out[1] = px[1];
          out[2] = px[2];
          out[3] = 255;
          continue;
        }
        const std::uint8_t* px = row + static_cast<std::size_t>(x) * 4U;
        if (packed) {
          decode_2101010(px, format, out);
        } else if (format == shm::kArgb8888 || format == shm::kXrgb8888) {
          out[0] = px[2];
          out[1] = px[1];
          out[2] = px[0];
          out[3] = format == shm::kXrgb8888 ? 255 : px[3];
        } else if (format == shm::kAbgr8888 || format == shm::kXbgr8888) {
          out[0] = px[0];
          out[1] = px[1];
          out[2] = px[2];
          out[3] = format == shm::kXbgr8888 ? 255 : px[3];
        } else {
          out[0] = px[0];
          out[1] = px[1];
          out[2] = px[2];
          out[3] = 255;
        }
      }
    }
    if (y_inverted) {
      flip_vertical(image);
    }
    return image;
  }

  void orient_capture(Image& image, int transform, int logical_width, int logical_height) {
    if (transform <= 0 || transform > 7 || image.rgba.empty()) {
      return;
    }
    const bool quarter_turn = transform % 2 == 1; // 90, 270, flipped-90, flipped-270.
    if (quarter_turn
        && logical_width > 0
        && logical_height > 0
        && image.width != image.height
        && (image.width > image.height) == (logical_width > logical_height)) {
      return; // Already turned the way the output is seen.
    }
    switch (transform) {
    case 1: // 90
      rotate(image, true);
      break;
    case 2: // 180
      flip_horizontal(image);
      flip_vertical(image);
      break;
    case 3: // 270
      rotate(image, false);
      break;
    case 4: // flipped
      flip_horizontal(image);
      break;
    case 5: // flipped-90
      flip_horizontal(image);
      rotate(image, true);
      break;
    case 6: // flipped-180
      flip_vertical(image);
      break;
    case 7: // flipped-270
      flip_horizontal(image);
      rotate(image, false);
      break;
    default:
      break;
    }
  }

  // ---- Fingerprint -------------------------------------------------------------------------------

  Verify parse_verify(std::string_view result) {
    static const std::map<std::string_view, Verify> kResults = {
        {"verify-no-match", Verify::NoMatch},
        {"verify-match", Verify::Match},
        {"verify-retry-scan", Verify::Retry},
        {"verify-swipe-too-short", Verify::SwipeTooShort},
        {"verify-finger-not-centered", Verify::NotCentered},
        {"verify-remove-and-retry", Verify::RemoveAndRetry},
        {"verify-disconnected", Verify::Disconnected},
        {"verify-unknown-error", Verify::Error},
    };
    const auto found = kResults.find(result);
    return found == kResults.end() ? Verify::Invalid : found->second;
  }

  // ---- Marker --------------------------------------------------------------------------------------

  std::filesystem::path marker_path(const std::filesystem::path& runtime_dir) {
    return runtime_dir.empty() ? std::filesystem::path{} : runtime_dir / "shelly-locked";
  }

} // namespace shelly::lock
