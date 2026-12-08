#include "RectRenderer.hpp"

#include <algorithm>
#include <cmath>

namespace Aporia::graphics_internal {

namespace {

// Hardware scissor for a rounded clip's bounding box. The rounded corners are
// handled by the fragment shader's SDF clip; the scissor rejects the rest of the
// quad before rasterisation.
VkRect2D makeScissorRect(const UiClipRect& clip, std::uint32_t width, std::uint32_t height) noexcept {
    const int x0 = std::max(0, static_cast<int>(std::floor(clip.x)));
    const int y0 = std::max(0, static_cast<int>(std::floor(clip.y)));
    const int x1 = std::min(static_cast<int>(width),
                            static_cast<int>(std::ceil(clip.x + clip.width)));
    const int y1 = std::min(static_cast<int>(height),
                            static_cast<int>(std::ceil(clip.y + clip.height)));
    VkRect2D scissor{};
    scissor.offset = {x0, y0};
    scissor.extent = {static_cast<std::uint32_t>(std::max(0, x1 - x0)),
                      static_cast<std::uint32_t>(std::max(0, y1 - y0))};
    return scissor;
}

bool sameScissor(const VkRect2D& a, const VkRect2D& b) noexcept {
    return a.offset.x == b.offset.x && a.offset.y == b.offset.y &&
           a.extent.width == b.extent.width && a.extent.height == b.extent.height;
}

// UI push constants. The first five vec4s match RectRenderer::PushConstants
// (shared with the tonemap layout); the two clip vec4s live in the unused tail
// of that layout, so the tonemap shader is untouched.
struct UiPush {
    float rect[4];
    float color[4];
    float radius[4];
    float smoothing[4];
    float blur[4];
    float clipRect[4];   // x, y, width, height in pixels
    float clipParams[4]; // x = radius, y = enabled
};

UiPush makePushConstants(
        const UiRect& rect,
        const UiColor& color,
        float radius,
        const BlurConfig& blur,
        float viewportWidth,
        float viewportHeight,
        const UiClipRect& clip) noexcept {
    UiPush push{};
    push.rect[0] = rect.x;
    push.rect[1] = rect.y;
    push.rect[2] = rect.width;
    push.rect[3] = rect.height;
    push.color[0] = color.r;
    push.color[1] = color.g;
    push.color[2] = color.b;
    push.color[3] = color.a;
    push.radius[0] = radius;
    push.radius[1] = radius;
    push.radius[2] = radius;
    push.radius[3] = radius;
    push.smoothing[0] = 1.0f;
    push.smoothing[1] = blur.displaySpaceSource ? 1.0f : 0.0f;
    // The UI vertex shader needs the viewport size to place the rect quad.
    push.smoothing[2] = viewportWidth;
    push.smoothing[3] = viewportHeight;
    push.blur[0] = static_cast<float>(blur.mode);
    push.blur[1] = blur.radius;
    push.blur[2] = blur.intensity;
    if (clip.enabled) {
        push.clipRect[0] = clip.x;
        push.clipRect[1] = clip.y;
        push.clipRect[2] = clip.width;
        push.clipRect[3] = clip.height;
        push.clipParams[0] = clip.cornerRadius;
        push.clipParams[1] = 1.0f;
    }
    return push;
}

void submitQuad(VkCommandBuffer commandBuffer, VkPipelineLayout pipelineLayout,
                const UiPush& push) noexcept {
    vkCmdPushConstants(commandBuffer, pipelineLayout,
                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, sizeof(push), &push);
    vkCmdDraw(commandBuffer, 4, 1, 0, 0);
}

} // namespace

void RectRenderer::drawRect(VkCommandBuffer commandBuffer, VkPipelineLayout pipelineLayout,
                            const UiRect& rect, const UiColor& color,
                            float viewportWidth, float viewportHeight,
                            const UiClipRect& clip) const noexcept {
    submitQuad(commandBuffer, pipelineLayout,
               makePushConstants(rect, color, 0.0f, {}, viewportWidth, viewportHeight, clip));
}

void RectRenderer::drawRoundedRect(VkCommandBuffer commandBuffer, VkPipelineLayout pipelineLayout,
                                   const UiRect& rect, const UiColor& color,
                                   float radius,
                                   float viewportWidth, float viewportHeight,
                                   const UiClipRect& clip) const noexcept {
    submitQuad(commandBuffer, pipelineLayout,
               makePushConstants(rect, color, radius, {}, viewportWidth, viewportHeight, clip));
}

void RectRenderer::drawBlurredRect(VkCommandBuffer commandBuffer, VkPipelineLayout pipelineLayout,
                                   const UiRect& rect, const UiColor& color, float radius,
                                   const BlurConfig& blur,
                                   float viewportWidth, float viewportHeight,
                                   const UiClipRect& clip) const noexcept {
    submitQuad(commandBuffer, pipelineLayout,
               makePushConstants(rect, color, radius, blur, viewportWidth, viewportHeight, clip));
}

void RectRenderer::draw(VkCommandBuffer commandBuffer, VkPipelineLayout pipelineLayout,
                        std::uint32_t width, std::uint32_t height,
                        const UiDrawList& drawList) const noexcept {
    if (drawList.roundedRects.empty() || commandBuffer == VK_NULL_HANDLE ||
        pipelineLayout == VK_NULL_HANDLE || width == 0 || height == 0) {
        return;
    }

    const VkRect2D fullScissor{{0, 0}, {width, height}};
    VkRect2D activeScissor = fullScissor;
    bool scissorDirty = true;

    for (const auto& item : drawList.roundedRects) {
        // A rect can override the list radius (e.g. a circular speed sign).
        const float radius = item.first.cornerRadius >= 0.0f
            ? item.first.cornerRadius
            : drawList.cornerRadius;
        const bool useClip = item.first.clipToDrawListClip && drawList.clip.enabled;
        const UiClipRect& clip = useClip ? drawList.clip : UiClipRect{};

        // Hardware scissor: clip to the panel's bounds before rasterisation.
        const VkRect2D scissor = useClip ? makeScissorRect(drawList.clip, width, height)
                                         : fullScissor;
        if (scissorDirty || !sameScissor(scissor, activeScissor)) {
            vkCmdSetScissor(commandBuffer, 0, 1, &scissor);
            activeScissor = scissor;
            scissorDirty = false;
        }
        if (scissor.extent.width == 0 || scissor.extent.height == 0) {
            continue;
        }

        if (drawList.blur.mode != BlurMode::None) {
            drawBlurredRect(commandBuffer, pipelineLayout, item.first, item.second,
                            radius, drawList.blur,
                            static_cast<float>(width), static_cast<float>(height), clip);
        } else if (radius > 0.0f) {
            drawRoundedRect(commandBuffer, pipelineLayout, item.first, item.second,
                            radius,
                            static_cast<float>(width), static_cast<float>(height), clip);
        } else {
            drawRect(commandBuffer, pipelineLayout, item.first, item.second,
                     static_cast<float>(width), static_cast<float>(height), clip);
        }
    }

    // Restore the full-viewport scissor for whatever is drawn after the UI.
    if (!sameScissor(activeScissor, fullScissor)) {
        vkCmdSetScissor(commandBuffer, 0, 1, &fullScissor);
    }
}

} // namespace Aporia::graphics_internal
