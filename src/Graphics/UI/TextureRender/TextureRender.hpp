#pragma once

#include "Aporia/Core/Export.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace Aporia {
class Graphics;
class TextureHandle;
}

namespace Aporia::graphics_internal {

// TextureRender: draw a fullscreen texture, no fuss.
//
// One responsibility: put a texture on screen unchanged. It can be fed two ways:
//
//   loadImage(path)      - decode a PNG/JPEG file, upload it, blit it.
//   useTexture(handle)   - blit a texture the engine already owns (a shader
//                          output, a render target, a procedurally uploaded
//                          texture, ...). No file, no decode, no upload.
//
// Decoding has no external dependencies: it uses the single-header stb_image
// already vendored in extern/stb (its own inflate/DCT; no zlib/libjpeg to
// link, no new library). PNG and JPEG both decode to straight RGBA8; the only
// difference between formats is at decode time. The CPU side only ever touches
// the C++ standard library; the only non-std step is handing RGBA8 to the
// engine's texture store and blitting it fullscreen
// (shaders/world/image.vert/.frag), which bypasses lighting, shadows, HDR and
// the tonemap - the texels reach the screen unchanged. PNG may carry alpha;
// JPEG is always opaque.
class APORIA_API TextureRender {
public:
    struct Image {
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        std::vector<std::uint8_t> rgba;  // straight RGBA8, width*height*4
    };

    // Decode a PNG or JPEG file into RGBA8. Returns false on missing file /
    // unsupported or bad image. No external dependencies (header-only stb_image; STL output).
    [[nodiscard]] static bool decodeImage(const std::string& path, Image& out);

    // Decode PNG. Thin alias of decodeImage (stb_image picks by content/extension).
    [[nodiscard]] static bool decodePng(const std::string& path, Image& out) { return decodeImage(path, out); }
    // Decode JPEG. Thin alias of decodeImage (stb_image picks by content/extension).
    [[nodiscard]] static bool decodeJpeg(const std::string& path, Image& out) { return decodeImage(path, out); }

    // Decode `imagePath` and upload a fresh engine texture. Works for PNG and JPEG.
    [[nodiscard]] bool loadImage(Aporia::Graphics& graphics, const std::string& imagePath);
    // Thin helpers.
    [[nodiscard]] bool loadPng(Aporia::Graphics& graphics, const std::string& pngPath) { return loadImage(graphics, pngPath); }
    [[nodiscard]] bool loadJpeg(Aporia::Graphics& graphics, const std::string& jpegPath) { return loadImage(graphics, jpegPath); }

    // Use an engine texture that already exists (shader output, render target,
    // procedural upload, ...). No decode, no upload, and this object does NOT
    // own the handle - it is never destroyed here. `width`/`height` are
    // optional bookkeeping for callers that want them.
    bool useTexture(Aporia::TextureHandle texture, std::uint32_t width = 0, std::uint32_t height = 0);

    // Handle currently blitted (invalid when nothing is set).
    [[nodiscard]] Aporia::TextureHandle texture() const;

    // Draw the current texture fullscreen into the final target and present one
    // frame. Returns false if nothing is set or the frame was not submitted.
    [[nodiscard]] bool blit(Aporia::Graphics& graphics) const;

    // Convenience: load + blit in one call.
    [[nodiscard]] bool blitImage(Aporia::Graphics& graphics, const std::string& imagePath);

    // Thin per-format convenience wrappers (load + blit).
    [[nodiscard]] bool blitPng(Aporia::Graphics& graphics, const std::string& pngPath);
    [[nodiscard]] bool blitJpeg(Aporia::Graphics& graphics, const std::string& jpegPath);

    // Forget the current texture (does not destroy the GPU resource).
    void reset() noexcept;

    [[nodiscard]] bool loaded() const noexcept { return loaded_; }
    [[nodiscard]] std::uint32_t width() const noexcept { return width_; }
    [[nodiscard]] std::uint32_t height() const noexcept { return height_; }

private:
    bool loaded_ = false;
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    // Engine texture handle stored opaquely to keep this header light.
    std::uint64_t textureValue_ = 0;
};

} // namespace Aporia::graphics_internal
