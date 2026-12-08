#version 450

// UI vertex stage: emit a quad that covers exactly the pushed rect instead of a
// fullscreen quad. The fragment shader discards everything outside the rounded
// rect, so a fullscreen quad makes every UI rect cost a full screen of
// fragments; with ~200 map rects that dominated the frame time.

layout(push_constant) uniform UiPush {
    vec4 rect;       // pixel x, y, width, height
    vec4 color;
    vec4 radius;     // TL, TR, BR, BL radius in pixels
    vec4 smoothing;  // x = derivative smoothing, y = display-space source,
                     // z/w = viewport width/height (set by RectRenderer)
    vec4 blur;       // x mode, y radius, z intensity
} ui;

layout(location = 0) out vec2 fragUv;

void main() {
    const vec2 corners[4] = vec2[4](
        vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0), vec2(1.0, 1.0));
    const vec2 t = corners[gl_VertexIndex];

    const vec2 viewport = max(ui.smoothing.zw, vec2(1.0));
    const vec2 pixel = ui.rect.xy + t * ui.rect.zw;

    // Blur samples need screen-space UV, still top-left origin.
    fragUv = clamp(pixel / viewport, 0.0, 1.0);

    // Vulkan NDC: x right, y down, top-left origin for gl_FragCoord.
    vec2 ndc = vec2(pixel.x / viewport.x * 2.0 - 1.0,
                    pixel.y / viewport.y * 2.0 - 1.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
}
