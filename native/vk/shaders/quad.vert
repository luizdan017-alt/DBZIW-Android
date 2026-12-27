#version 450
layout(location = 0) in vec2 inPos;
layout(location = 1) in vec2 inUv;
layout(location = 2) in vec4 inColor;
layout(location = 0) out vec2 vUv;
layout(location = 1) out vec4 vColor;
layout(push_constant) uniform PC { float depth; } pc;
void main() {
    vUv = inUv;
    vColor = inColor;
    gl_Position = vec4(inPos, pc.depth, 1.0);
}
