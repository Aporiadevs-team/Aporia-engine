#version 450

// Image blit: sample the decoded PNG/JPEG texture as-is. No lighting, no
// tonemap, no alpha blending - the colour that was uploaded is the colour on
// screen.

layout(set = 0, binding = 0) uniform sampler2D imageSampler;
layout(location = 0) in vec2 inTexCoord;
layout(location = 0) out vec4 outColor;

void main() {
    outColor = texture(imageSampler, clamp(inTexCoord, vec2(0.0), vec2(1.0)));
}
