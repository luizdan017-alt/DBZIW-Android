#version 450
layout(location = 0) in vec2 vUv;
layout(location = 1) in vec4 vColor;
layout(set = 0, binding = 0) uniform sampler2D uIdx;   /* indices (R8) */
layout(set = 0, binding = 1) uniform sampler2D uPal;   /* paleta 256x1 (RGBA8) */
layout(location = 0) out vec4 outColor;
void main() {
    float i = texture(uIdx, vUv).r * 255.0;
    outColor = texture(uPal, vec2((i + 0.5) / 256.0, 0.5)) * vColor;
}
