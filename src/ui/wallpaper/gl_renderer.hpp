#pragma once

#include "core/lock.hpp"
#include "core/wallpaper.hpp"
#include "services/wallpaper_service.hpp"

#include <array>
#include <epoxy/gl.h>
#include <string>

namespace shelly::ui::wallpaper_ui {

  // The GL side of a wallpaper surface (WALL-05, ARCH-23; docs/parity/wallpaper.md): the
  // reference's twelve transition shaders and its fill-mode sampling, ported verbatim, and
  // the backdrop's blur and tint. Lives in one GtkGLArea's context: every call needs that
  // context current, which GtkGLArea arranges in its realize, render and unrealize.
  class GlRenderer {
  public:
    using Color = std::array<float, 4>; // Straight alpha, 0 to 1.

    struct Texture {
      GLuint id = 0;
      int width = 0;
      int height = 0;
      bool opaque = true;

      [[nodiscard]] bool valid() const { return id != 0; }
    };

    // One side of a transition: an image, or a plain colour (the "nothing" a startup
    // transition fades in from).
    struct Source {
      const Texture* texture = nullptr;
      Color color{0.0F, 0.0F, 0.0F, 0.0F};
    };

    struct Frame {
      Source from;
      Source to;
      wallpaper::Transition transition = wallpaper::Transition::Fade;
      float progress = 0.0F;
      wallpaper::TransitionParams params;
      wallpaper::FillMode fill_mode = wallpaper::FillMode::Crop;
      Color fill{0.0F, 0.0F, 0.0F, 1.0F};
      wallpaper::Span span;
      float width = 0.0F; // The surface in logical pixels, as the sampling shader measures.
      float height = 0.0F;
    };

    struct Post {
      float blur_radius = 0.0F; // Texels; under 0.5 is no blur.
      Color tint{0.0F, 0.0F, 0.0F, 1.0F};
      float tint_intensity = 0.0F;
    };

    // Which programs a context needs: the wallpaper's every effect; a still image with the
    // backdrop's blur and tint (the lock background); or the lock's transition cover alone.
    enum class Use { Wallpaper, Still, Cover };

    GlRenderer() = default;
    ~GlRenderer() = default;
    GlRenderer(const GlRenderer&) = delete;
    GlRenderer& operator=(const GlRenderer&) = delete;

    // Builds the programs for this context. False, with `error` set, when it cannot.
    bool init(bool es, int major, std::string& error, Use use = Use::Wallpaper);
    // Deletes everything this renderer made in the context.
    void release();
    [[nodiscard]] bool ready() const { return ready_; }
    [[nodiscard]] int max_texture_size() const { return max_texture_size_; }

    [[nodiscard]] Texture upload(const services::WallpaperService::Image& image);
    // A desktop capture (LOCK-07).
    [[nodiscard]] Texture upload(const lock::Image& image);
    void destroy(Texture& texture);

    // Draws the wallpaper into the bound framebuffer, whose size is the viewport.
    void draw(const Frame& frame, int viewport_width, int viewport_height);

    // The backdrop (docs/parity/wallpaper.md, "Backdrop"): the frame blurred and tinted, made
    // into an offscreen buffer only when `rebuild`, then copied to `target`. The lock
    // screen's background is drawn the same way (docs/parity/lockscreen.md, point 15).
    void draw_backdrop(
        const Frame& frame, const Post& post, bool rebuild, GLuint target, int viewport_width, int viewport_height
    );

    // The lock screen's transition cover (LOCK-07; docs/parity/lockscreen.md, "Locking"):
    // the desktop capture on a transparent target, masked by the reference's lock effect at
    // `progress` (0 covers everything, 1 nothing), premultiplied, for GTK to lay over the
    // lock screen.
    void draw_cover(
        const Texture& capture, wallpaper::Transition transition, float progress,
        const wallpaper::TransitionParams& params, int viewport_width, int viewport_height
    );

  private:
    struct Program {
      GLuint id = 0;
      GLint position = -1;
      std::array<GLint, 32> uniforms{};
    };
    struct Offscreen {
      GLuint framebuffer = 0;
      GLuint texture = 0;
      int width = 0;
      int height = 0;
    };

    Texture upload_rgba(const std::uint8_t* pixels, int width, int height, bool opaque);
    bool build(Program& program, const std::string& vertex, const std::string& fragment, std::string& error);
    void bind_quad(const Program& program) const;
    void ensure_offscreen(Offscreen& buffer, int width, int height);
    void release_offscreen(Offscreen& buffer);

    bool ready_ = false;
    bool es_ = true;
    bool mipmaps_ = true;
    bool vertex_arrays_ = true;
    int max_texture_size_ = 0;
    std::string vertex_prefix_;
    std::string fragment_prefix_;
    GLuint quad_ = 0;
    GLuint vertex_array_ = 0;
    std::array<Program, wallpaper::kTransitions.size()> transitions_{};
    Program blur_;
    Program copy_;
    Program tint_;
    Program cover_;
    Offscreen result_;
    Offscreen scratch_;
  };

} // namespace shelly::ui::wallpaper_ui
