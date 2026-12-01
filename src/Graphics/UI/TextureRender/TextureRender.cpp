#include "TextureRender.hpp"

#include "Aporia/Graphics/Graphics.hpp"

#include <stb_image.h>

namespace Aporia::graphics_internal {

bool TextureRender::decodeImage(const std::string& path, Image& out) {
    int width = 0;
    int height = 0;
    int channels = 0;
    // Force straight RGBA8 regardless of source color type; stb owns inflate
    // (PNG) and DCT/Huffman (JPEG). stb_image picks PNG vs JPEG by content.
    stbi_uc* pixels = stbi_load(path.c_str(), &width, &height, &channels, STBI_rgb_alpha);
    if (pixels == nullptr || width <= 0 || height <= 0) {
        out = Image{};
        return false;
    }

    const std::size_t byteCount =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
    out.width = static_cast<std::uint32_t>(width);
    out.height = static_cast<std::uint32_t>(height);
    out.rgba.assign(pixels, pixels + byteCount);
    stbi_image_free(pixels);
    return true;
}

bool TextureRender::loadImage(Aporia::Graphics& graphics, const std::string& imagePath) {
    Image image;
    if (!decodeImage(imagePath, image)) {
        reset();
        return false;
    }

    Aporia::TextureDesc desc{};
    desc.width = image.width;
    desc.height = image.height;
    desc.format = Aporia::TextureFormat::Rgba8Unorm;
    desc.pixels = image.rgba.data();
    desc.dataSize = image.rgba.size();
    // An image is a single sheet: never wrap the edge texel at UV 0/1.
    desc.wrap = Aporia::SamplerMode::Clamp;

    const Aporia::TextureHandle texture = graphics.createTexture2D(desc);
    if (!texture.valid()) {
        reset();
        return false;
    }

    textureValue_ = texture.value();
    width_ = image.width;
    height_ = image.height;
    loaded_ = true;
    return true;
}

bool TextureRender::useTexture(Aporia::TextureHandle texture, std::uint32_t width, std::uint32_t height) {
    if (!texture.valid()) {
        reset();
        return false;
    }
    textureValue_ = texture.value();
    width_ = width;
    height_ = height;
    loaded_ = true;
    return true;
}

Aporia::TextureHandle TextureRender::texture() const {
    return Aporia::TextureHandle(textureValue_);
}

void TextureRender::reset() noexcept {
    loaded_ = false;
    width_ = 0;
    height_ = 0;
    textureValue_ = 0;
}

bool TextureRender::blit(Aporia::Graphics& graphics) const {
    if (!loaded_ || textureValue_ == 0) {
        return false;
    }
    return graphics.drawTexture2D(Aporia::TextureHandle(textureValue_));
}

bool TextureRender::blitImage(Aporia::Graphics& graphics, const std::string& imagePath) {
    if (!loadImage(graphics, imagePath)) {
        return false;
    }
    return blit(graphics);
}

bool TextureRender::blitPng(Aporia::Graphics& graphics, const std::string& pngPath) {
    return blitImage(graphics, pngPath);
}

bool TextureRender::blitJpeg(Aporia::Graphics& graphics, const std::string& jpegPath) {
    return blitImage(graphics, jpegPath);
}

} // namespace Aporia::graphics_internal
