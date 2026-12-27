#version 450
#extension GL_GOOGLE_include_directive : require
layout(location = 0) in vec2 v_uv;
layout(set = 0, binding = 0) uniform sampler2D u_tex;
layout(location = 0) out vec4 o_col;
#include "gs_slots.glsl"
void main() {
  vec4 t = vec4(0.5 * (texture(u_tex, v_uv).rgb + texture(u_tex, v_uv + vec2(0.0, u_dv)).rgb), 1.0);
  o_col = vec4(clamp(vec3(dot(t, u_r0), dot(t, u_r1), dot(t, u_r2)), 0.0, 1.0), 1.0);
}
