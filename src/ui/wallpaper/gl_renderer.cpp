// The transition shaders, the fill-mode sampling and the blur are ported from Noctalia
// (src/shell/render/programs/wallpaper_program.cpp, wallpaper_sampling_glsl.h;
// lib/render/programs/blur_program.cpp). Copyright (c) 2026 noctalia-dev, MIT licence
// (REF-21).
#include "ui/wallpaper/gl_renderer.hpp"

#include "core/log.hpp"

#include <algorithm>
#include <vector>

namespace shelly::ui::wallpaper_ui {

  namespace {

    constexpr log::Domain kLog{"wallpaper"};

    // ---- Shaders --------------------------------------------------------------------------------
    //
    // GLSL ES 1.00, as in the reference. On a desktop GL core context a prologue maps the few
    // words that changed (point 11).

    constexpr const char* kVertexShader = R"(
attribute vec2 a_position;
varying vec2 v_texcoord;

void main() {
    v_texcoord = a_position;
    gl_Position = vec4(a_position.x * 2.0 - 1.0, 1.0 - a_position.y * 2.0, 0.0, 1.0);
}
)";

    constexpr const char* kCommonPrefix = R"(
precision highp float;

uniform sampler2D u_source1;
uniform sampler2D u_source2;
uniform float u_sourceKind1;
uniform float u_sourceKind2;
uniform vec4 u_sourceColor1;
uniform vec4 u_sourceColor2;
uniform float u_progress;
uniform float u_imageWidth1;
uniform float u_imageHeight1;
uniform float u_imageWidth2;
uniform float u_imageHeight2;
uniform vec4 u_fillColor;

varying vec2 v_texcoord;
)";

    constexpr const char* kSamplingSource = R"(
uniform float u_fillMode;
uniform float u_screenWidth;
uniform float u_screenHeight;
uniform vec2 u_spanOffset;
uniform vec2 u_spanMonitorSize;
uniform vec2 u_spanTotalSize;

vec2 calculateWallpaperUV(vec2 uv, float imgWidth, float imgHeight) {
    vec2 transformedUV = uv;

    if (u_fillMode < 0.5) {
        vec2 screenPixel = uv * vec2(u_screenWidth, u_screenHeight);
        vec2 imageOffset = (vec2(u_screenWidth, u_screenHeight) - vec2(imgWidth, imgHeight)) * 0.5;
        vec2 imagePixel = screenPixel - imageOffset;
        transformedUV = imagePixel / vec2(imgWidth, imgHeight);
    } else if (u_fillMode < 1.5) {
        float scale = max(u_screenWidth / imgWidth, u_screenHeight / imgHeight);
        vec2 scaledImageSize = vec2(imgWidth, imgHeight) * scale;
        vec2 offset = (scaledImageSize - vec2(u_screenWidth, u_screenHeight)) / scaledImageSize;
        transformedUV = uv * (vec2(1.0) - offset) + offset * 0.5;
    } else if (u_fillMode < 2.5) {
        float scale = min(u_screenWidth / imgWidth, u_screenHeight / imgHeight);
        vec2 scaledImageSize = vec2(imgWidth, imgHeight) * scale;
        vec2 offset = (vec2(u_screenWidth, u_screenHeight) - scaledImageSize) * 0.5;
        vec2 screenPixel = uv * vec2(u_screenWidth, u_screenHeight);
        vec2 imagePixel = (screenPixel - offset) / scale;
        transformedUV = imagePixel / vec2(imgWidth, imgHeight);
    } else if (u_fillMode < 3.5) {
        // Stretch uses the output UV unchanged.
    } else if (u_fillMode < 4.5) {
        vec2 screenPixel = uv * vec2(u_screenWidth, u_screenHeight);
        transformedUV = screenPixel / vec2(imgWidth, imgHeight);
    } else if (u_spanTotalSize.x <= 0.0 || u_spanTotalSize.y <= 0.0) {
        float scale = max(u_screenWidth / imgWidth, u_screenHeight / imgHeight);
        vec2 scaledImageSize = vec2(imgWidth, imgHeight) * scale;
        vec2 offset = (scaledImageSize - vec2(u_screenWidth, u_screenHeight)) / scaledImageSize;
        transformedUV = uv * (vec2(1.0) - offset) + offset * 0.5;
    } else {
        vec2 imageSize = vec2(imgWidth, imgHeight);
        float scale = max(u_spanTotalSize.x / imageSize.x, u_spanTotalSize.y / imageSize.y);
        vec2 scaledImageSize = imageSize * scale;
        vec2 desktopPixel = u_spanOffset + uv * u_spanMonitorSize;
        vec2 imagePixel = desktopPixel + (scaledImageSize - u_spanTotalSize) * 0.5;
        transformedUV = imagePixel / scaledImageSize;
    }

    return transformedUV;
}

bool wallpaperUVOutside(vec2 uv) {
    return uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0;
}
)";

    constexpr const char* kCommonSuffix = R"(
vec4 sampleWithFillMode(sampler2D tex, vec2 uv, float imgWidth, float imgHeight) {
    vec2 transformedUV = calculateWallpaperUV(uv, imgWidth, imgHeight);

    if (u_fillMode > 3.5 && u_fillMode < 4.5) {
        // Repeat binds the textures with GL_REPEAT; fract() here would break mip selection at tile edges.
        return texture2D(tex, transformedUV);
    }

    if (wallpaperUVOutside(transformedUV)) {
        return u_fillColor;
    }

    return texture2D(tex, transformedUV);
}

vec4 sampleSource(sampler2D tex, vec2 uv, float imgWidth, float imgHeight, float sourceKind, vec4 sourceColor) {
    if (sourceKind > 0.5) {
        return sourceColor;
    }
    return sampleWithFillMode(tex, uv, imgWidth, imgHeight);
}
)";

    constexpr const char* kFadeFragment = R"(
void main() {
    vec2 uv = v_texcoord;
    vec4 color1 = sampleSource(u_source1, uv, u_imageWidth1, u_imageHeight1, u_sourceKind1, u_sourceColor1);
    vec4 color2 = sampleSource(u_source2, uv, u_imageWidth2, u_imageHeight2, u_sourceKind2, u_sourceColor2);
    gl_FragColor = mix(color1, color2, u_progress);
}
)";

    constexpr const char* kWipeFragment = R"(
uniform float u_direction;
uniform float u_smoothness;

void main() {
    vec2 uv = v_texcoord;
    vec4 color1 = sampleSource(u_source1, uv, u_imageWidth1, u_imageHeight1, u_sourceKind1, u_sourceColor1);
    vec4 color2 = sampleSource(u_source2, uv, u_imageWidth2, u_imageHeight2, u_sourceKind2, u_sourceColor2);

    float mappedSmoothness = mix(0.001, 0.5, u_smoothness * u_smoothness);
    float extendedProgress = u_progress * (1.0 + 2.0 * mappedSmoothness) - mappedSmoothness;
    float edge = 0.0;
    float factor = 0.0;

    if (u_direction < 0.5) {
        edge = 1.0 - extendedProgress;
        factor = smoothstep(edge - mappedSmoothness, edge + mappedSmoothness, uv.x);
        gl_FragColor = mix(color1, color2, factor);
    }
    else if (u_direction < 1.5) {
        edge = extendedProgress;
        factor = smoothstep(edge - mappedSmoothness, edge + mappedSmoothness, uv.x);
        gl_FragColor = mix(color2, color1, factor);
    }
    else if (u_direction < 2.5) {
        edge = 1.0 - extendedProgress;
        factor = smoothstep(edge - mappedSmoothness, edge + mappedSmoothness, uv.y);
        gl_FragColor = mix(color1, color2, factor);
    }
    else {
        edge = extendedProgress;
        factor = smoothstep(edge - mappedSmoothness, edge + mappedSmoothness, uv.y);
        gl_FragColor = mix(color2, color1, factor);
    }
}
)";

    constexpr const char* kDiscFragment = R"(
uniform float u_smoothness;
uniform float u_centerX;
uniform float u_centerY;
uniform float u_aspectRatio;

void main() {
    vec2 uv = v_texcoord;
    vec4 color1 = sampleSource(u_source1, uv, u_imageWidth1, u_imageHeight1, u_sourceKind1, u_sourceColor1);
    vec4 color2 = sampleSource(u_source2, uv, u_imageWidth2, u_imageHeight2, u_sourceKind2, u_sourceColor2);

    float mappedSmoothness = mix(0.001, 0.5, u_smoothness * u_smoothness);

    vec2 center = vec2(u_centerX, u_centerY);
    vec2 aspectUV = vec2(uv.x * u_aspectRatio, uv.y);
    vec2 aspectCenter = vec2(center.x * u_aspectRatio, center.y);
    float dist = distance(aspectUV, aspectCenter);

    // Calculate max distance to corners
    float maxDist = 0.0;
    maxDist = max(maxDist, distance(aspectCenter, vec2(0.0, 0.0)));
    maxDist = max(maxDist, distance(aspectCenter, vec2(u_aspectRatio, 0.0)));
    maxDist = max(maxDist, distance(aspectCenter, vec2(0.0, 1.0)));
    maxDist = max(maxDist, distance(aspectCenter, vec2(u_aspectRatio, 1.0)));

    float radius = u_progress * (maxDist + 2.0 * mappedSmoothness) - mappedSmoothness;
    float factor = smoothstep(radius - mappedSmoothness, radius + mappedSmoothness, dist);
    gl_FragColor = mix(color2, color1, factor);
}
)";

    constexpr const char* kStripesFragment = R"(
uniform float u_smoothness;
uniform float u_aspectRatio;
uniform float u_stripeCount;
uniform float u_angle;

void main() {
    vec2 uv = v_texcoord;
    vec4 color1 = sampleSource(u_source1, uv, u_imageWidth1, u_imageHeight1, u_sourceKind1, u_sourceColor1);
    vec4 color2 = sampleSource(u_source2, uv, u_imageWidth2, u_imageHeight2, u_sourceKind2, u_sourceColor2);

    float mappedSmoothness = mix(0.001, 0.3, u_smoothness * u_smoothness);

    float rad = radians(u_angle);
    float cosA = cos(rad);
    float sinA = sin(rad);
    vec2 aspectUV = vec2(uv.x * u_aspectRatio, uv.y);

    float stripeCoord = aspectUV.x * cosA + aspectUV.y * sinA;
    float perpCoord = -aspectUV.x * sinA + aspectUV.y * cosA;

    float totalStripes = u_stripeCount;
    float maxStripeCoord = u_aspectRatio * abs(cosA) + abs(sinA);
    float stripeWidth = maxStripeCoord / totalStripes;

    float stripePos = stripeCoord / stripeWidth;
    float stripeIndex = floor(stripePos);
    float isOdd = mod(stripeIndex, 2.0);

    float maxPerp = u_aspectRatio * abs(sinA) + abs(cosA);
    float normalizedPerp = perpCoord / maxPerp;

    float delay = abs(normalizedPerp) * 0.3;
    float localProgress = clamp((u_progress - delay) / (1.0 - delay), 0.0, 1.0);

    float edge;
    float localFrac = fract(stripePos);
    float factor;
    if (isOdd > 0.5) {
        edge = mix(1.0 + mappedSmoothness, -mappedSmoothness, localProgress);
        factor = smoothstep(edge - mappedSmoothness, edge + mappedSmoothness, localFrac);
        gl_FragColor = mix(color1, color2, factor);
    } else {
        edge = mix(-mappedSmoothness, 1.0 + mappedSmoothness, localProgress);
        factor = smoothstep(edge - mappedSmoothness, edge + mappedSmoothness, localFrac);
        gl_FragColor = mix(color2, color1, factor);
    }
}
)";

    constexpr const char* kZoomFragment = R"(
void main() {
    vec2 uv = v_texcoord;

    float zoom = 0.15;

    // Old image zooms in (grows toward viewer) while fading out
    float scale1 = 1.0 + zoom * u_progress;
    vec2 uv1 = (uv - 0.5) / scale1 + 0.5;

    // New image arrives slightly zoomed in, returns to normal scale while fading in
    float scale2 = 1.0 + zoom * (1.0 - u_progress);
    vec2 uv2 = (uv - 0.5) / scale2 + 0.5;

    vec4 color1 = sampleSource(u_source1, uv1, u_imageWidth1, u_imageHeight1, u_sourceKind1, u_sourceColor1);
    vec4 color2 = sampleSource(u_source2, uv2, u_imageWidth2, u_imageHeight2, u_sourceKind2, u_sourceColor2);

    gl_FragColor = mix(color1, color2, u_progress);
}
)";

    constexpr const char* kHoneycombFragment = R"(
uniform float u_cellSize;
uniform float u_centerX;
uniform float u_centerY;
uniform float u_aspectRatio;
uniform float u_smoothness;

vec2 hexRound(float q, float r) {
    float x = q;
    float z = r;
    float y = -x - z;

    float rx = floor(x + 0.5);
    float ry = floor(y + 0.5);
    float rz = floor(z + 0.5);

    float dx = abs(rx - x);
    float dy = abs(ry - y);
    float dz = abs(rz - z);

    if (dx > dy && dx > dz) {
        rx = -ry - rz;
    } else if (dy > dz) {
        ry = -rx - rz;
    } else {
        rz = -rx - ry;
    }

    return vec2(rx, rz);
}

void main() {
    vec2 uv = v_texcoord;
    vec4 color1 = sampleSource(u_source1, uv, u_imageWidth1, u_imageHeight1, u_sourceKind1, u_sourceColor1);
    vec4 color2 = sampleSource(u_source2, uv, u_imageWidth2, u_imageHeight2, u_sourceKind2, u_sourceColor2);

    float mappedSmoothness = mix(0.001, 0.5, u_smoothness * u_smoothness);

    float size = u_cellSize;
    vec2 aspectUV = vec2(uv.x * u_aspectRatio, uv.y);

    float q = (aspectUV.x * (2.0 / 3.0)) / size;
    float r = ((-aspectUV.x / 3.0) + (sqrt(3.0) / 3.0) * aspectUV.y) / size;

    vec2 hexCoord = hexRound(q, r);

    // Convert back to screen space for cell center
    float cellCenterX = (hexCoord.x * 1.5) * size;
    float cellCenterY = (hexCoord.x * sqrt(3.0) / 2.0 + hexCoord.y * sqrt(3.0)) * size;
    vec2 cellCenter = vec2(cellCenterX, cellCenterY);

    vec2 waveOrigin = vec2(u_centerX * u_aspectRatio, u_centerY);
    float dist = distance(cellCenter, waveOrigin);

    float maxDist = 0.0;
    maxDist = max(maxDist, distance(waveOrigin, vec2(0.0, 0.0)));
    maxDist = max(maxDist, distance(waveOrigin, vec2(u_aspectRatio, 0.0)));
    maxDist = max(maxDist, distance(waveOrigin, vec2(0.0, 1.0)));
    maxDist = max(maxDist, distance(waveOrigin, vec2(u_aspectRatio, 1.0)));

    float radius = u_progress * (maxDist + 2.0 * mappedSmoothness) - mappedSmoothness;
    float factor = smoothstep(radius - mappedSmoothness, radius + mappedSmoothness, dist);
    gl_FragColor = mix(color2, color1, factor);
}
)";

    constexpr const char* kVortexFragment = R"(
uniform float u_centerX;
uniform float u_centerY;
uniform float u_aspectRatio;
uniform float u_smoothness;

void main() {
    vec2 uv = v_texcoord;
    vec4 color1 = sampleSource(u_source1, uv, u_imageWidth1, u_imageHeight1, u_sourceKind1, u_sourceColor1);
    vec4 color2 = sampleSource(u_source2, uv, u_imageWidth2, u_imageHeight2, u_sourceKind2, u_sourceColor2);

    float mappedSmoothness = mix(0.001, 0.5, u_smoothness * u_smoothness);
    float feather = max(0.015, mappedSmoothness * 1.5);
    vec2 center = vec2(u_centerX * u_aspectRatio, u_centerY);
    vec2 aspectUV = vec2(uv.x * u_aspectRatio, uv.y);
    vec2 delta = aspectUV - center;
    float dist = length(delta);
    float angle = atan(delta.y, delta.x) + (1.0 - u_progress) * 3.14159265;
    float normAngle = (angle + 3.14159265) / 6.2831853;
    float arms = 3.0;
    float spiral = dist + fract(normAngle * arms) * 0.25;

    float maxDist = length(max(center, vec2(u_aspectRatio, 1.0) - center));
    float edge = u_progress * (maxDist + 0.25 + 2.0 * feather) - feather;
    float factor = smoothstep(edge - feather, edge + feather, spiral);
    gl_FragColor = mix(color2, color1, factor);
}
)";

    constexpr const char* kPixelFragment = R"(
uniform float u_cellSize;
uniform float u_centerX;
uniform float u_centerY;
uniform float u_aspectRatio;
uniform float u_smoothness;

void main() {
    vec2 uv = v_texcoord;
    vec4 color1 = sampleSource(u_source1, uv, u_imageWidth1, u_imageHeight1, u_sourceKind1, u_sourceColor1);
    vec4 color2 = sampleSource(u_source2, uv, u_imageWidth2, u_imageHeight2, u_sourceKind2, u_sourceColor2);

    float mappedSmoothness = mix(0.001, 0.5, u_smoothness * u_smoothness);
    float feather = max(0.02, mappedSmoothness * 1.5);
    vec2 center = vec2(u_centerX * u_aspectRatio, u_centerY);
    vec2 aspectUV = vec2(uv.x * u_aspectRatio, uv.y);

    float size = max(u_cellSize * 0.75, 0.02);
    vec2 cell = floor(aspectUV / size);
    float noise = fract(sin(dot(cell, vec2(12.9898, 78.233))) * 43758.5453);

    float maxDist = length(max(center, vec2(u_aspectRatio, 1.0) - center));
    float distNorm = distance(aspectUV, center) / max(maxDist, 0.001);
    float threshold = mix(distNorm, noise, 0.35);

    float edge = u_progress * (1.0 + 2.0 * feather) - feather;
    float factor = smoothstep(edge - feather, edge + feather, threshold);
    gl_FragColor = mix(color2, color1, factor);
}
)";

    constexpr const char* kDiamondFragment = R"(
uniform float u_cellSize;
uniform float u_centerX;
uniform float u_centerY;
uniform float u_aspectRatio;
uniform float u_smoothness;

void main() {
    vec2 uv = v_texcoord;
    vec4 color1 = sampleSource(u_source1, uv, u_imageWidth1, u_imageHeight1, u_sourceKind1, u_sourceColor1);
    vec4 color2 = sampleSource(u_source2, uv, u_imageWidth2, u_imageHeight2, u_sourceKind2, u_sourceColor2);

    float mappedSmoothness = mix(0.001, 0.5, u_smoothness * u_smoothness);
    float feather = max(0.05, mappedSmoothness * 2.5);
    vec2 center = vec2(u_centerX * u_aspectRatio, u_centerY);
    vec2 aspectUV = vec2(uv.x * u_aspectRatio, uv.y);

    float size = max(u_cellSize * 1.15, 0.0345);
    vec2 cellIndex = floor(aspectUV / size);
    vec2 cellCenter = (cellIndex + 0.5) * size;
    vec2 inCell = abs(aspectUV - cellCenter) / (size * 0.5);
    float diamondMetric = inCell.x + inCell.y;

    float maxDist = length(max(center, vec2(u_aspectRatio, 1.0) - center));
    float delay = (distance(cellCenter, center) / max(maxDist, 0.001)) * 0.4;
    float localProgress = clamp((u_progress - delay) / max(1.0 - delay, 0.0001), 0.0, 1.0);
    float radius = localProgress * (2.0 + 2.0 * feather) - feather;
    float factor = smoothstep(radius - feather, radius + feather, diamondMetric);
    gl_FragColor = mix(color2, color1, factor);
}
)";

    constexpr const char* kGoldenFragment = R"(
uniform float u_angle;
uniform float u_centerX;
uniform float u_centerY;
uniform float u_aspectRatio;
uniform float u_smoothness;

void main() {
    vec2 uv = v_texcoord;
    vec4 color1 = sampleSource(u_source1, uv, u_imageWidth1, u_imageHeight1, u_sourceKind1, u_sourceColor1);
    vec4 color2 = sampleSource(u_source2, uv, u_imageWidth2, u_imageHeight2, u_sourceKind2, u_sourceColor2);

    float mappedSmoothness = mix(0.001, 0.5, u_smoothness * u_smoothness);
    float feather = max(0.02, mappedSmoothness * 1.6);
    vec2 center = vec2(u_centerX * u_aspectRatio, u_centerY);
    vec2 aspectUV = vec2(uv.x * u_aspectRatio, uv.y);
    vec2 delta = aspectUV - center;
    float dist = length(delta);
    float angle = atan(delta.y, delta.x);

    float maxDist = length(max(center, vec2(u_aspectRatio, 1.0) - center));

    // Golden ratio logarithmic spiral (growth rate b = ln(1.6180339887) / (pi / 2) = 0.306349)
    float b = 0.306349;
    float phase = radians(u_angle) + u_progress * 6.2831853;
    float deltaTheta = mod(angle - phase, 6.2831853);
    float goldenDist = (dist / max(maxDist, 0.001)) * exp(-b * deltaTheta);

    float edge = u_progress * (1.0 + 2.0 * feather) - feather;
    float factor = smoothstep(edge - feather, edge + feather, goldenDist);
    gl_FragColor = mix(color2, color1, factor);
}
)";

    constexpr const char* kMeltFragment = R"(
uniform float u_angle;
uniform float u_smoothness;

void main() {
    vec2 uv = v_texcoord;
    vec4 color1 = sampleSource(u_source1, uv, u_imageWidth1, u_imageHeight1, u_sourceKind1, u_sourceColor1);
    vec4 color2 = sampleSource(u_source2, uv, u_imageWidth2, u_imageHeight2, u_sourceKind2, u_sourceColor2);

    float mappedSmoothness = mix(0.001, 0.5, u_smoothness * u_smoothness);
    float feather = max(0.02, mappedSmoothness * 1.5);

    // Multi-harmonic organic liquid melt wave
    float wave = sin(uv.x * 14.0 + radians(u_angle)) * 0.05
               + sin(uv.x * 32.0 - radians(u_angle) * 1.5) * 0.025
               + cos(uv.x * 7.0 + 1.2) * 0.04;

    float drip = uv.y + wave;
    float waveAmplitude = 0.115;
    float sweepSpan = 1.0 + 2.0 * waveAmplitude;
    float edge = u_progress * (sweepSpan + 2.0 * feather) - waveAmplitude - feather;
    float factor = smoothstep(edge - feather, edge + feather, drip);
    gl_FragColor = mix(color2, color1, factor);
}
)";

    constexpr const char* kCrtFragment = R"(
uniform float u_aspectRatio;
uniform float u_smoothness;

// Old-TV power-off: the current wallpaper squashes into a glowing horizontal line over
// the new wallpaper, the line pinches into a dot, and the dot fades out. Returns
// premultiplied color.
vec4 crtColor(vec2 uv, float progress, float edge) {
    float squash = smoothstep(0.0, 0.55, progress);
    float pinch = smoothstep(0.5, 0.85, progress);
    float whiten = smoothstep(0.2, 0.55, progress);
    float dotFade = 1.0 - smoothstep(0.85, 1.0, progress);
    float thickness = 0.004;

    float scaleY = mix(1.0, thickness, squash);
    float scaleX = max(mix(1.0, 0.0, pinch), thickness / max(u_aspectRatio, 0.0001));

    // Box in aspect-corrected space: square corners while squashing, rounding in only
    // during the pinch so the final dot is circular.
    vec2 p = vec2((uv.x - 0.5) * u_aspectRatio, uv.y - 0.5);
    vec2 halfSize = vec2(scaleX * u_aspectRatio, scaleY) * 0.5;
    float corner = min(halfSize.x, halfSize.y) * pinch;
    vec2 q = abs(p) - halfSize + corner;
    float dist = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - corner;
    float mask = 1.0 - smoothstep(-edge, edge, dist);

    vec2 sampleUV = clamp((uv - 0.5) / vec2(scaleX, scaleY) + 0.5, 0.0, 1.0);
    vec4 texel = sampleSource(u_source1, sampleUV, u_imageWidth1, u_imageHeight1, u_sourceKind1, u_sourceColor1);
    vec3 color = mix(texel.rgb, vec3(1.0), whiten);
    float content = mask * dotFade;
    float glow = exp(-max(dist, 0.0) * 90.0) * whiten * dotFade * 0.6;

    float alpha = clamp(content + glow, 0.0, 1.0);
    vec3 rgb = min(color * content + vec3(glow), vec3(alpha));
    return vec4(rgb, alpha);
}

void main() {
    vec2 uv = v_texcoord;
    vec4 color2 = sampleSource(u_source2, uv, u_imageWidth2, u_imageHeight2, u_sourceKind2, u_sourceColor2);

    float edge = mix(0.0015, 0.02, u_smoothness * u_smoothness);
    vec4 crt = crtColor(uv, u_progress, edge);
    gl_FragColor = vec4(crt.rgb + color2.rgb * (1.0 - crt.a), 1.0);
}
)";

    // The backdrop's passes. Offscreen buffers are drawn with the same flip as the screen
    // (row 0 at the top), so they are sampled upside down.

    // Separable Gaussian blur with a fixed 81-tap loop (-40..40); u_radius sets how many
    // taps count.
    constexpr const char* kBlurFragment = R"(
precision highp float;
uniform sampler2D u_texture;
uniform vec2 u_texelSize;
uniform vec2 u_direction;
uniform float u_radius;
varying vec2 v_texcoord;

void main() {
    vec2 base = vec2(v_texcoord.x, 1.0 - v_texcoord.y);
    vec4 color = vec4(0.0);
    float total = 0.0;
    float sigma = max(u_radius / 2.0, 0.0001);
    for (int i = -40; i <= 40; i++) {
        if (abs(float(i)) > u_radius) continue;
        float fi = float(i);
        float w = exp(-fi * fi / (2.0 * sigma * sigma));
        vec2 offset = u_direction * u_texelSize * fi;
        color += texture2D(u_texture, base + offset) * w;
        total += w;
    }
    gl_FragColor = color / total;
}
)";

    constexpr const char* kCopyFragment = R"(
precision highp float;
uniform sampler2D u_texture;
varying vec2 v_texcoord;

void main() {
    gl_FragColor = texture2D(u_texture, vec2(v_texcoord.x, 1.0 - v_texcoord.y));
}
)";

    constexpr const char* kTintFragment = R"(
precision highp float;
uniform vec4 u_color;
varying vec2 v_texcoord;

void main() {
    gl_FragColor = u_color;
}
)";

    // The lock screen's transition (src/shell/render/programs/lockscreen_transition_program.cpp,
    // verbatim but for the quad): the capture's coverage shrinks as u_progress goes from 0 to
    // 1, revealing what lies beneath. Premultiplied output.
    constexpr const char* kCoverFragment = R"(
precision highp float;
uniform sampler2D u_texture;
uniform float u_transition;
uniform float u_progress;
uniform float u_opacity;
uniform float u_direction;
uniform float u_smoothness;
uniform vec2 u_center;
uniform float u_aspect_ratio;
uniform float u_stripe_count;
uniform float u_angle;
uniform float u_cell_size;
varying vec2 v_texcoord;

vec2 hex_round(float q, float r) {
    float x = q;
    float z = r;
    float y = -x - z;
    float rx = floor(x + 0.5);
    float ry = floor(y + 0.5);
    float rz = floor(z + 0.5);
    float dx = abs(rx - x);
    float dy = abs(ry - y);
    float dz = abs(rz - z);
    if (dx > dy && dx > dz) {
        rx = -ry - rz;
    } else if (dy > dz) {
        ry = -rx - rz;
    } else {
        rz = -rx - ry;
    }
    return vec2(rx, rz);
}

float max_distance_to_corners(vec2 center, float aspect) {
    vec2 corner_delta = max(center, vec2(aspect, 1.0) - center);
    return length(corner_delta);
}

float wipe_coverage(vec2 uv, float progress, float smoothness) {
    float extended = progress * (1.0 + 2.0 * smoothness) - smoothness;
    float factor;
    if (u_direction < 0.5) {
        float edge = 1.0 - extended;
        factor = smoothstep(edge - smoothness, edge + smoothness, uv.x);
    } else if (u_direction < 1.5) {
        float edge = extended;
        factor = smoothstep(edge - smoothness, edge + smoothness, uv.x);
        factor = 1.0 - factor;
    } else if (u_direction < 2.5) {
        float edge = 1.0 - extended;
        factor = smoothstep(edge - smoothness, edge + smoothness, uv.y);
    } else {
        float edge = extended;
        factor = smoothstep(edge - smoothness, edge + smoothness, uv.y);
        factor = 1.0 - factor;
    }
    return 1.0 - factor;
}

float disc_coverage(vec2 uv, float progress, float smoothness) {
    vec2 aspect_uv = vec2(uv.x * u_aspect_ratio, uv.y);
    vec2 center = vec2(u_center.x * u_aspect_ratio, u_center.y);
    float max_dist = max_distance_to_corners(center, u_aspect_ratio);
    float radius = progress * (max_dist + 2.0 * smoothness) - smoothness;
    return smoothstep(radius - smoothness, radius + smoothness, distance(aspect_uv, center));
}

float stripe_coverage(vec2 uv, float progress, float smoothness) {
    float rad = radians(u_angle);
    float cos_a = cos(rad);
    float sin_a = sin(rad);
    vec2 aspect_uv = vec2(uv.x * u_aspect_ratio, uv.y);
    float stripe_coord = aspect_uv.x * cos_a + aspect_uv.y * sin_a;
    float perp_coord = -aspect_uv.x * sin_a + aspect_uv.y * cos_a;
    float max_stripe_coord = u_aspect_ratio * abs(cos_a) + abs(sin_a);
    float stripe_width = max_stripe_coord / max(u_stripe_count, 1.0);
    float stripe_pos = stripe_coord / max(stripe_width, 0.0001);
    float odd = mod(floor(stripe_pos), 2.0);
    float max_perp = u_aspect_ratio * abs(sin_a) + abs(cos_a);
    float delay = abs(perp_coord / max(max_perp, 0.0001)) * 0.3;
    float local_progress = clamp((progress - delay) / max(1.0 - delay, 0.0001), 0.0, 1.0);
    float local_fraction = fract(stripe_pos);
    if (odd > 0.5) {
        float edge = mix(1.0 + smoothness, -smoothness, local_progress);
        return 1.0 - smoothstep(edge - smoothness, edge + smoothness, local_fraction);
    }
    float edge = mix(-smoothness, 1.0 + smoothness, local_progress);
    return smoothstep(edge - smoothness, edge + smoothness, local_fraction);
}

float honeycomb_coverage(vec2 uv, float progress, float smoothness) {
    float size = max(u_cell_size, 0.0001);
    vec2 aspect_uv = vec2(uv.x * u_aspect_ratio, uv.y);
    float q = (aspect_uv.x * (2.0 / 3.0)) / size;
    float r = ((-aspect_uv.x / 3.0) + (sqrt(3.0) / 3.0) * aspect_uv.y) / size;
    vec2 hex = hex_round(q, r);
    vec2 cell_center = vec2(
        hex.x * 1.5 * size,
        (hex.x * sqrt(3.0) / 2.0 + hex.y * sqrt(3.0)) * size
    );
    vec2 center = vec2(u_center.x * u_aspect_ratio, u_center.y);
    float max_dist = max_distance_to_corners(center, u_aspect_ratio);
    float radius = progress * (max_dist + 2.0 * smoothness) - smoothness;
    return smoothstep(radius - smoothness, radius + smoothness, distance(cell_center, center));
}

float vortex_coverage(vec2 uv, float progress, float smoothness) {
    vec2 aspect_uv = vec2(uv.x * u_aspect_ratio, uv.y);
    vec2 center = vec2(u_center.x * u_aspect_ratio, u_center.y);
    vec2 delta = aspect_uv - center;
    float dist = length(delta);
    float angle = atan(delta.y, delta.x) + (1.0 - progress) * 3.14159265;
    float norm_angle = (angle + 3.14159265) / 6.2831853;
    float arms = 3.0;
    float spiral = dist + fract(norm_angle * arms) * 0.25;
    float max_dist = max_distance_to_corners(center, u_aspect_ratio);
    float feather = max(0.015, smoothness * 1.5);
    float edge = progress * (max_dist + 0.25 + 2.0 * feather) - feather;
    return smoothstep(edge - feather, edge + feather, spiral);
}

float pixelate_coverage(vec2 uv, float progress, float smoothness) {
    vec2 aspect_uv = vec2(uv.x * u_aspect_ratio, uv.y);
    vec2 center = vec2(u_center.x * u_aspect_ratio, u_center.y);
    float size = max(u_cell_size * 0.75, 0.02);
    vec2 cell = floor(aspect_uv / size);
    float noise = fract(sin(dot(cell, vec2(12.9898, 78.233))) * 43758.5453);
    float max_dist = max_distance_to_corners(center, u_aspect_ratio);
    float dist_norm = distance(aspect_uv, center) / max(max_dist, 0.001);
    float threshold = mix(dist_norm, noise, 0.35);
    float feather = max(0.02, smoothness * 1.5);
    float edge = progress * (1.0 + 2.0 * feather) - feather;
    return smoothstep(edge - feather, edge + feather, threshold);
}

float diamond_coverage(vec2 uv, float progress, float smoothness) {
    vec2 aspect_uv = vec2(uv.x * u_aspect_ratio, uv.y);
    vec2 center = vec2(u_center.x * u_aspect_ratio, u_center.y);
    float size = max(u_cell_size * 1.15, 0.0345);
    vec2 cell_index = floor(aspect_uv / size);
    vec2 cell_center = (cell_index + 0.5) * size;
    vec2 in_cell = abs(aspect_uv - cell_center) / (size * 0.5);
    float diamond_metric = in_cell.x + in_cell.y;
    float max_dist = max_distance_to_corners(center, u_aspect_ratio);
    float delay = (distance(cell_center, center) / max(max_dist, 0.001)) * 0.4;
    float local_progress = clamp((progress - delay) / max(1.0 - delay, 0.0001), 0.0, 1.0);
    float feather = max(0.05, smoothness * 2.5);
    float radius = local_progress * (2.0 + 2.0 * feather) - feather;
    return smoothstep(radius - feather, radius + feather, diamond_metric);
}

float golden_coverage(vec2 uv, float progress, float smoothness) {
    vec2 aspect_uv = vec2(uv.x * u_aspect_ratio, uv.y);
    vec2 center = vec2(u_center.x * u_aspect_ratio, u_center.y);
    vec2 delta = aspect_uv - center;
    float dist = length(delta);
    float angle = atan(delta.y, delta.x);
    float max_dist = max_distance_to_corners(center, u_aspect_ratio);
    float b = 0.306349;
    float phase = radians(u_angle) + progress * 6.2831853;
    float delta_theta = mod(angle - phase, 6.2831853);
    float golden_dist = (dist / max(max_dist, 0.001)) * exp(-b * delta_theta);
    float feather = max(0.02, smoothness * 1.6);
    float edge = progress * (1.0 + 2.0 * feather) - feather;
    return smoothstep(edge - feather, edge + feather, golden_dist);
}

float melt_coverage(vec2 uv, float progress, float smoothness) {
    float feather = max(0.02, smoothness * 1.5);
    float wave = sin(uv.x * 14.0 + radians(u_angle)) * 0.05
               + sin(uv.x * 32.0 - radians(u_angle) * 1.5) * 0.025
               + cos(uv.x * 7.0 + 1.2) * 0.04;
    float drip = uv.y + wave;
    float wave_amplitude = 0.115;
    float sweep_span = 1.0 + 2.0 * wave_amplitude;
    float edge = progress * (sweep_span + 2.0 * feather) - wave_amplitude - feather;
    return smoothstep(edge - feather, edge + feather, drip);
}

vec4 crt_color(vec2 uv, float progress, float edge) {
    float squash = smoothstep(0.0, 0.55, progress);
    float pinch = smoothstep(0.5, 0.85, progress);
    float whiten = smoothstep(0.2, 0.55, progress);
    float dot_fade = 1.0 - smoothstep(0.85, 1.0, progress);
    float thickness = 0.004;
    float scale_y = mix(1.0, thickness, squash);
    float scale_x = max(mix(1.0, 0.0, pinch), thickness / max(u_aspect_ratio, 0.0001));
    vec2 p = vec2((uv.x - 0.5) * u_aspect_ratio, uv.y - 0.5);
    vec2 half_size = vec2(scale_x * u_aspect_ratio, scale_y) * 0.5;
    float corner = min(half_size.x, half_size.y) * pinch;
    vec2 q = abs(p) - half_size + corner;
    float dist = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - corner;
    float mask = 1.0 - smoothstep(-edge, edge, dist);
    vec2 sample_uv = clamp((uv - 0.5) / vec2(scale_x, scale_y) + 0.5, 0.0, 1.0);
    vec4 texel = texture2D(u_texture, sample_uv);
    vec3 color = mix(texel.rgb, vec3(1.0), whiten);
    float content = mask * dot_fade * texel.a;
    float glow = exp(-max(dist, 0.0) * 90.0) * whiten * dot_fade * 0.6;
    float alpha = clamp(content + glow, 0.0, 1.0);
    vec3 rgb = min(color * content + vec3(glow), vec3(alpha));
    return vec4(rgb, alpha);
}

void main() {
    float progress = clamp(u_progress, 0.0, 1.0);
    vec2 uv = v_texcoord;
    float coverage = 1.0 - progress;
    float smoothness = mix(0.001, 0.5, u_smoothness * u_smoothness);

    if (progress <= 0.00001) {
        coverage = 1.0;
    } else if (progress >= 0.99999) {
        coverage = 0.0;
    } else if (u_transition < 0.5) {
        coverage = 1.0 - progress;
    } else if (u_transition < 1.5) {
        coverage = wipe_coverage(uv, progress, smoothness);
    } else if (u_transition < 2.5) {
        coverage = disc_coverage(uv, progress, smoothness);
    } else if (u_transition < 3.5) {
        coverage = stripe_coverage(uv, progress, mix(0.001, 0.3, u_smoothness * u_smoothness));
    } else if (u_transition < 4.5) {
        float scale = 1.0 + 0.15 * progress;
        uv = (uv - 0.5) / scale + 0.5;
        coverage = 1.0 - progress;
    } else if (u_transition < 5.5) {
        coverage = honeycomb_coverage(uv, progress, smoothness);
    } else if (u_transition < 6.5) {
        coverage = vortex_coverage(uv, progress, smoothness);
    } else if (u_transition < 7.5) {
        coverage = pixelate_coverage(uv, progress, smoothness);
    } else if (u_transition < 8.5) {
        coverage = diamond_coverage(uv, progress, smoothness);
    } else if (u_transition < 9.5) {
        coverage = golden_coverage(uv, progress, smoothness);
    } else if (u_transition < 10.5) {
        coverage = melt_coverage(uv, progress, smoothness);
    } else {
        float edge = mix(0.0015, 0.02, u_smoothness * u_smoothness);
        gl_FragColor = crt_color(uv, progress, edge) * clamp(u_opacity, 0.0, 1.0);
        return;
    }

    vec4 texel = texture2D(u_texture, uv);
    float alpha = texel.a * clamp(coverage * u_opacity, 0.0, 1.0);
    gl_FragColor = vec4(texel.rgb * alpha, alpha);
}
)";

    // Uniform slots of the transition programs.
    enum Slot : std::size_t {
      kSource1,
      kSource2,
      kSourceKind1,
      kSourceKind2,
      kSourceColor1,
      kSourceColor2,
      kProgress,
      kImageWidth1,
      kImageHeight1,
      kImageWidth2,
      kImageHeight2,
      kFillColor,
      kFillMode,
      kScreenWidth,
      kScreenHeight,
      kSpanOffset,
      kSpanMonitorSize,
      kSpanTotalSize,
      kDirection,
      kSmoothness,
      kCenterX,
      kCenterY,
      kAspectRatio,
      kStripeCount,
      kAngle,
      kCellSize,
      kSlotCount,
    };

    constexpr const char* kSlotNames[kSlotCount] = {
        "u_source1",   "u_source2",     "u_sourceKind1",  "u_sourceKind2", "u_sourceColor1",    "u_sourceColor2",
        "u_progress",  "u_imageWidth1", "u_imageHeight1", "u_imageWidth2", "u_imageHeight2",    "u_fillColor",
        "u_fillMode",  "u_screenWidth", "u_screenHeight", "u_spanOffset",  "u_spanMonitorSize", "u_spanTotalSize",
        "u_direction", "u_smoothness",  "u_centerX",      "u_centerY",     "u_aspectRatio",     "u_stripeCount",
        "u_angle",     "u_cellSize",
    };

    // Post-processing slots.
    enum PostSlot : std::size_t { kTexture, kTexelSize, kBlurDirection, kRadius, kColor, kPostSlotCount };
    constexpr const char* kPostSlotNames[kPostSlotCount] = {
        "u_texture", "u_texelSize", "u_direction", "u_radius", "u_color"
    };

    // The lock cover's slots.
    enum CoverSlot : std::size_t {
      kCoverTexture,
      kCoverTransition,
      kCoverProgress,
      kCoverOpacity,
      kCoverDirection,
      kCoverSmoothness,
      kCoverCenter,
      kCoverAspectRatio,
      kCoverStripeCount,
      kCoverAngle,
      kCoverCellSize,
      kCoverSlotCount,
    };
    constexpr const char* kCoverSlotNames[kCoverSlotCount] = {
        "u_texture", "u_transition",   "u_progress",     "u_opacity", "u_direction", "u_smoothness",
        "u_center",  "u_aspect_ratio", "u_stripe_count", "u_angle",   "u_cell_size",
    };

    const char* fragment_for(wallpaper::Transition transition) {
      switch (transition) {
      case wallpaper::Transition::Fade:
        return kFadeFragment;
      case wallpaper::Transition::Wipe:
        return kWipeFragment;
      case wallpaper::Transition::Disc:
        return kDiscFragment;
      case wallpaper::Transition::Stripes:
        return kStripesFragment;
      case wallpaper::Transition::Zoom:
        return kZoomFragment;
      case wallpaper::Transition::Honeycomb:
        return kHoneycombFragment;
      case wallpaper::Transition::Vortex:
        return kVortexFragment;
      case wallpaper::Transition::Pixel:
        return kPixelFragment;
      case wallpaper::Transition::Diamond:
        return kDiamondFragment;
      case wallpaper::Transition::Golden:
        return kGoldenFragment;
      case wallpaper::Transition::Melt:
        return kMeltFragment;
      case wallpaper::Transition::Crt:
        return kCrtFragment;
      }
      return kFadeFragment;
    }

    std::string shader_log(GLuint object, bool program) {
      GLint length = 0;
      if (program) {
        glGetProgramiv(object, GL_INFO_LOG_LENGTH, &length);
      } else {
        glGetShaderiv(object, GL_INFO_LOG_LENGTH, &length);
      }
      std::vector<char> text(static_cast<std::size_t>(std::max(length, 1)), '\0');
      if (program) {
        glGetProgramInfoLog(object, length, nullptr, text.data());
      } else {
        glGetShaderInfoLog(object, length, nullptr, text.data());
      }
      return std::string(text.data());
    }

    GLuint compile(GLenum kind, const std::string& source, std::string& error) {
      const GLuint shader = glCreateShader(kind);
      const char* text = source.c_str();
      glShaderSource(shader, 1, &text, nullptr);
      glCompileShader(shader);
      GLint ok = GL_FALSE;
      glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
      if (ok != GL_TRUE) {
        error = shader_log(shader, false);
        glDeleteShader(shader);
        return 0;
      }
      return shader;
    }

    void set_color(GLint location, const GlRenderer::Color& color) {
      if (location >= 0) {
        glUniform4f(location, color[0], color[1], color[2], color[3]);
      }
    }

    void set_float(GLint location, float value) {
      if (location >= 0) {
        glUniform1f(location, value);
      }
    }

    void set_wrap(GLenum wrap) {
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, static_cast<GLint>(wrap));
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, static_cast<GLint>(wrap));
    }

  } // namespace

  bool GlRenderer::init(bool es, int major, std::string& error, Use use) {
    es_ = es;
    // GLES 2 has neither vertex arrays nor mipmaps of every size; GTK normally gives 3 or more.
    vertex_arrays_ = !es || major >= 3;
    mipmaps_ = !es || major >= 3;
    if (es) {
      vertex_prefix_ = "#version 100\n";
      fragment_prefix_ = "#version 100\n";
    } else {
      // A core profile has no attribute/varying/texture2D/gl_FragColor (point 11).
      vertex_prefix_ = "#version 150\n#define attribute in\n#define varying out\n";
      fragment_prefix_ = "#version 150\n#define varying in\n#define texture2D texture\n"
                         "out vec4 shelly_FragColor;\n#define gl_FragColor shelly_FragColor\n";
    }

    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_texture_size_);

    static constexpr float kQuad[] = {
        0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 1.0F, 1.0F, 0.0F, 1.0F, 1.0F,
    };
    glGenBuffers(1, &quad_);
    glBindBuffer(GL_ARRAY_BUFFER, quad_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (vertex_arrays_) {
      glGenVertexArrays(1, &vertex_array_);
    }

    for (const wallpaper::TransitionInfo& info : wallpaper::kTransitions) {
      // A still image is drawn by the Fade program at progress 0; the cover needs none.
      if (use == Use::Cover || (use == Use::Still && info.transition != wallpaper::Transition::Fade)) {
        continue;
      }
      Program& program = transitions_[static_cast<std::size_t>(info.transition)];
      const std::string fragment =
          std::string(kCommonPrefix) + kSamplingSource + kCommonSuffix + fragment_for(info.transition);
      if (!build(program, kVertexShader, fragment, error)) {
        error = std::string(info.name) + ": " + error;
        release();
        return false;
      }
      for (std::size_t slot = 0; slot < kSlotCount; ++slot) {
        program.uniforms[slot] = glGetUniformLocation(program.id, kSlotNames[slot]);
      }
    }
    for (auto [program, fragment] :
         {std::pair{&blur_, kBlurFragment}, std::pair{&copy_, kCopyFragment}, std::pair{&tint_, kTintFragment}}) {
      if (use == Use::Cover) {
        break;
      }
      if (!build(*program, kVertexShader, fragment, error)) {
        release();
        return false;
      }
      for (std::size_t slot = 0; slot < kPostSlotCount; ++slot) {
        program->uniforms[slot] = glGetUniformLocation(program->id, kPostSlotNames[slot]);
      }
    }
    if (use == Use::Cover) {
      if (!build(cover_, kVertexShader, kCoverFragment, error)) {
        error = "lock cover: " + error;
        release();
        return false;
      }
      for (std::size_t slot = 0; slot < kCoverSlotCount; ++slot) {
        cover_.uniforms[slot] = glGetUniformLocation(cover_.id, kCoverSlotNames[slot]);
      }
    }
    ready_ = true;
    return true;
  }

  bool GlRenderer::build(Program& program, const std::string& vertex, const std::string& fragment, std::string& error) {
    const GLuint vertex_shader = compile(GL_VERTEX_SHADER, vertex_prefix_ + vertex, error);
    if (vertex_shader == 0) {
      return false;
    }
    const GLuint fragment_shader = compile(GL_FRAGMENT_SHADER, fragment_prefix_ + fragment, error);
    if (fragment_shader == 0) {
      glDeleteShader(vertex_shader);
      return false;
    }
    program.id = glCreateProgram();
    glAttachShader(program.id, vertex_shader);
    glAttachShader(program.id, fragment_shader);
    glBindAttribLocation(program.id, 0, "a_position");
    glLinkProgram(program.id);
    glDeleteShader(vertex_shader);
    glDeleteShader(fragment_shader);
    GLint ok = GL_FALSE;
    glGetProgramiv(program.id, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
      error = shader_log(program.id, true);
      glDeleteProgram(program.id);
      program.id = 0;
      return false;
    }
    program.position = glGetAttribLocation(program.id, "a_position");
    program.uniforms.fill(-1);
    return true;
  }

  void GlRenderer::release() {
    for (Program& program : transitions_) {
      if (program.id != 0) {
        glDeleteProgram(program.id);
        program.id = 0;
      }
    }
    for (Program* program : {&blur_, &copy_, &tint_, &cover_}) {
      if (program->id != 0) {
        glDeleteProgram(program->id);
        program->id = 0;
      }
    }
    release_offscreen(result_);
    release_offscreen(scratch_);
    if (quad_ != 0) {
      glDeleteBuffers(1, &quad_);
      quad_ = 0;
    }
    if (vertex_array_ != 0) {
      glDeleteVertexArrays(1, &vertex_array_);
      vertex_array_ = 0;
    }
    ready_ = false;
  }

  GlRenderer::Texture GlRenderer::upload(const services::WallpaperService::Image& image) {
    return upload_rgba(image.pixels.data(), image.width, image.height, image.opaque);
  }

  GlRenderer::Texture GlRenderer::upload(const lock::Image& image) {
    return upload_rgba(image.rgba.data(), image.width, image.height, true);
  }

  GlRenderer::Texture GlRenderer::upload_rgba(const std::uint8_t* pixels, int width, int height, bool opaque) {
    Texture texture;
    if (width <= 0 || height <= 0 || pixels == nullptr) {
      return texture;
    }
    glGenTextures(1, &texture.id);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture.id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    set_wrap(GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (mipmaps_) {
      // Smaller than the output in crop or fit: the mip levels keep it from shimmering.
      glGenerateMipmap(GL_TEXTURE_2D);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    } else {
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    texture.width = width;
    texture.height = height;
    texture.opaque = opaque;
    return texture;
  }

  void GlRenderer::destroy(Texture& texture) {
    if (texture.id != 0) {
      glDeleteTextures(1, &texture.id);
    }
    texture = Texture{};
  }

  void GlRenderer::bind_quad(const Program& program) const {
    if (vertex_arrays_) {
      glBindVertexArray(vertex_array_);
    }
    glBindBuffer(GL_ARRAY_BUFFER, quad_);
    const auto position = static_cast<GLuint>(program.position >= 0 ? program.position : 0);
    glVertexAttribPointer(position, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(position);
  }

  void GlRenderer::draw(const Frame& frame, int viewport_width, int viewport_height) {
    glViewport(0, 0, viewport_width, viewport_height);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    // The fill under everything (WALL-07): what shows around center and fit, and where
    // an image is transparent.
    glClearColor(frame.fill[0], frame.fill[1], frame.fill[2], 1.0F);
    glClear(GL_COLOR_BUFFER_BIT);
    if (!ready_) {
      return;
    }
    const bool from_image = frame.from.texture != nullptr && frame.from.texture->valid();
    // A transition is under way exactly when there is an incoming image; its other side may
    // be a colour (a startup transition fades in from nothing).
    const bool transitioning = frame.to.texture != nullptr && frame.to.texture->valid();
    if (!from_image && !transitioning) {
      return;
    }
    // Without an incoming side, the current one alone at progress 0 (the reference's node).
    const Source& from = frame.from;
    const Source& to = transitioning ? frame.to : frame.from;
    const Program& program =
        transitions_[static_cast<std::size_t>(transitioning ? frame.transition : wallpaper::Transition::Fade)];
    const auto& u = program.uniforms;

    glUseProgram(program.id);
    const bool repeat = frame.fill_mode == wallpaper::FillMode::Repeat;
    const auto bind_source = [&](GLenum unit, const Source& source) {
      glActiveTexture(unit);
      const GLuint id = source.texture != nullptr ? source.texture->id : 0;
      glBindTexture(GL_TEXTURE_2D, id);
      if (id != 0 && repeat) {
        // Repeat wraps in the sampler for the draw only, as the reference.
        set_wrap(GL_REPEAT);
      }
    };
    bind_source(GL_TEXTURE0, from);
    bind_source(GL_TEXTURE1, to);
    if (u[kSource1] >= 0) {
      glUniform1i(u[kSource1], 0);
    }
    if (u[kSource2] >= 0) {
      glUniform1i(u[kSource2], 1);
    }
    const auto kind = [](const Source& source) {
      return source.texture != nullptr && source.texture->valid() ? 0.0F : 1.0F;
    };
    set_float(u[kSourceKind1], kind(from));
    set_float(u[kSourceKind2], kind(to));
    set_color(u[kSourceColor1], from.color);
    set_color(u[kSourceColor2], to.color);
    set_float(u[kProgress], transitioning ? frame.progress : 0.0F);
    const auto width_of = [](const Source& source) {
      return source.texture != nullptr ? static_cast<float>(source.texture->width) : 1.0F;
    };
    const auto height_of = [](const Source& source) {
      return source.texture != nullptr ? static_cast<float>(source.texture->height) : 1.0F;
    };
    set_float(u[kImageWidth1], width_of(from));
    set_float(u[kImageHeight1], height_of(from));
    set_float(u[kImageWidth2], width_of(to));
    set_float(u[kImageHeight2], height_of(to));
    set_color(u[kFillColor], frame.fill);
    set_float(u[kFillMode], static_cast<float>(frame.fill_mode));
    set_float(u[kScreenWidth], frame.width);
    set_float(u[kScreenHeight], frame.height);
    if (u[kSpanOffset] >= 0) {
      glUniform2f(u[kSpanOffset], frame.span.offset_x, frame.span.offset_y);
    }
    if (u[kSpanMonitorSize] >= 0) {
      glUniform2f(u[kSpanMonitorSize], frame.span.monitor_width, frame.span.monitor_height);
    }
    if (u[kSpanTotalSize] >= 0) {
      glUniform2f(u[kSpanTotalSize], frame.span.total_width, frame.span.total_height);
    }
    const wallpaper::TransitionParams& p = frame.params;
    set_float(u[kDirection], p.direction);
    set_float(u[kSmoothness], p.smoothness);
    set_float(u[kCenterX], p.center_x);
    set_float(u[kCenterY], p.center_y);
    set_float(u[kAspectRatio], p.aspect_ratio);
    set_float(u[kStripeCount], p.stripe_count);
    set_float(u[kAngle], p.angle);
    set_float(u[kCellSize], p.cell_size);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    bind_quad(program);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glDisable(GL_BLEND);

    if (repeat) {
      for (GLenum unit : {GL_TEXTURE1, GL_TEXTURE0}) {
        glActiveTexture(unit);
        GLint bound = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
        if (bound != 0) {
          set_wrap(GL_CLAMP_TO_EDGE);
        }
      }
    }
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (vertex_arrays_) {
      glBindVertexArray(0);
    }
  }

  void GlRenderer::ensure_offscreen(Offscreen& buffer, int width, int height) {
    if (buffer.framebuffer != 0 && buffer.width == width && buffer.height == height) {
      return;
    }
    release_offscreen(buffer);
    glGenTextures(1, &buffer.texture);
    glBindTexture(GL_TEXTURE_2D, buffer.texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    set_wrap(GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenFramebuffers(1, &buffer.framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, buffer.framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, buffer.texture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
      kLog.warning("cannot make the backdrop's offscreen buffer ({}x{})", width, height);
    }
    buffer.width = width;
    buffer.height = height;
  }

  void GlRenderer::release_offscreen(Offscreen& buffer) {
    if (buffer.framebuffer != 0) {
      glDeleteFramebuffers(1, &buffer.framebuffer);
    }
    if (buffer.texture != 0) {
      glDeleteTextures(1, &buffer.texture);
    }
    buffer = Offscreen{};
  }

  void GlRenderer::draw_backdrop(
      const Frame& frame, const Post& post, bool rebuild, GLuint target, int viewport_width, int viewport_height
  ) {
    if (!ready_ || viewport_width <= 0 || viewport_height <= 0) {
      glBindFramebuffer(GL_FRAMEBUFFER, target);
      draw(frame, viewport_width, viewport_height);
      return;
    }
    if (rebuild || result_.width != viewport_width || result_.height != viewport_height) {
      ensure_offscreen(result_, viewport_width, viewport_height);
      ensure_offscreen(scratch_, viewport_width, viewport_height);
      glBindFramebuffer(GL_FRAMEBUFFER, result_.framebuffer);
      draw(frame, viewport_width, viewport_height);

      // Three rounds of horizontal then vertical blur, as the reference.
      constexpr int kRounds = 3;
      if (post.blur_radius >= 0.5F) {
        glUseProgram(blur_.id);
        const auto& u = blur_.uniforms;
        glUniform1i(u[kTexture], 0);
        glUniform2f(
            u[kTexelSize], 1.0F / static_cast<float>(viewport_width), 1.0F / static_cast<float>(viewport_height)
        );
        glUniform1f(u[kRadius], std::min(post.blur_radius, 40.0F));
        bind_quad(blur_);
        glActiveTexture(GL_TEXTURE0);
        for (int round = 0; round < kRounds; ++round) {
          glBindFramebuffer(GL_FRAMEBUFFER, scratch_.framebuffer);
          glBindTexture(GL_TEXTURE_2D, result_.texture);
          glUniform2f(u[kBlurDirection], 1.0F, 0.0F);
          glDrawArrays(GL_TRIANGLES, 0, 6);
          glBindFramebuffer(GL_FRAMEBUFFER, result_.framebuffer);
          glBindTexture(GL_TEXTURE_2D, scratch_.texture);
          glUniform2f(u[kBlurDirection], 0.0F, 1.0F);
          glDrawArrays(GL_TRIANGLES, 0, 6);
        }
        glBindTexture(GL_TEXTURE_2D, 0);
      }
      // The surface colour over it, premultiplied, so it stays opaque.
      if (post.tint_intensity > 0.001F) {
        glBindFramebuffer(GL_FRAMEBUFFER, result_.framebuffer);
        glUseProgram(tint_.id);
        const float t = post.tint_intensity;
        glUniform4f(tint_.uniforms[kColor], post.tint[0] * t, post.tint[1] * t, post.tint[2] * t, t);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        bind_quad(tint_);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glDisable(GL_BLEND);
      }
    }

    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glViewport(0, 0, viewport_width, viewport_height);
    glUseProgram(copy_.id);
    glUniform1i(copy_.uniforms[kTexture], 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, result_.texture);
    bind_quad(copy_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (vertex_arrays_) {
      glBindVertexArray(0);
    }
  }

  void GlRenderer::draw_cover(
      const Texture& capture, wallpaper::Transition transition, float progress,
      const wallpaper::TransitionParams& params, int viewport_width, int viewport_height
  ) {
    glViewport(0, 0, viewport_width, viewport_height);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glClearColor(0.0F, 0.0F, 0.0F, 0.0F);
    glClear(GL_COLOR_BUFFER_BIT);
    if (!ready_ || !capture.valid()) {
      return;
    }
    const auto& u = cover_.uniforms;
    glUseProgram(cover_.id);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, capture.id);
    if (u[kCoverTexture] >= 0) {
      glUniform1i(u[kCoverTexture], 0);
    }
    set_float(u[kCoverTransition], static_cast<float>(transition));
    set_float(u[kCoverProgress], std::clamp(progress, 0.0F, 1.0F));
    set_float(u[kCoverOpacity], 1.0F);
    set_float(u[kCoverDirection], params.direction);
    set_float(u[kCoverSmoothness], params.smoothness);
    if (u[kCoverCenter] >= 0) {
      glUniform2f(u[kCoverCenter], params.center_x, params.center_y);
    }
    set_float(u[kCoverAspectRatio], params.aspect_ratio);
    set_float(u[kCoverStripeCount], params.stripe_count);
    set_float(u[kCoverAngle], params.angle);
    set_float(u[kCoverCellSize], params.cell_size);
    glDisable(GL_BLEND); // The shader writes premultiplied colour over a cleared target.
    bind_quad(cover_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (vertex_arrays_) {
      glBindVertexArray(0);
    }
  }

} // namespace shelly::ui::wallpaper_ui
