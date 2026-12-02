#pragma once

// Alias kept for host/test code that refers to the image blit helper under its
// older name. ImageRender and TextureRender are the same facility: decode a
// PNG/JPEG, upload it as an engine texture and blit it fullscreen unchanged.
#include "TextureRender.hpp"

namespace Aporia::graphics_internal {
using ImageRender = TextureRender;
}
