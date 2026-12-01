#version 450

// Fullscreen triangle for a 1:1 image blit (PNG/JPEG). No vertex buffer, no
// camera: three vertices cover the whole viewport, UV (0,0) lands on the
// top-left texel so the image is not flipped.

layout(location = 0) out vec2 outTexCoord;

void main() {
    const vec2 positions[3] = vec2[3](
        vec2(-1.0, -1.0),
        vec2( 3.0, -1.0),
        vec2(-1.0,  3.0));
    const vec2 texCoords[3] = vec2[3](
        vec2(0.0, 0.0),
        vec2(2.0, 0.0),
        vec2(0.0, 2.0));
    gl_Position = vec4(positions[gl_VertexIndex], 0.0, 1.0);
    outTexCoord = texCoords[gl_VertexIndex];
}
