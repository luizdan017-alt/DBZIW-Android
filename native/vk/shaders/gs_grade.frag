#version 450
#extension GL_GOOGLE_include_directive : require
layout(location = 0) in vec2 v_uv;
layout(set = 0, binding = 0) uniform sampler2D u_tex;
layout(location = 0) out vec4 o_col;
#include "gs_slots.glsl"
void main() {
  vec3 c = texture(u_tex, v_uv).rgb;
  float l = dot(c, vec3(0.299, 0.587, 0.114));
  c = mix(vec3(l), c, u_grade.x) * u_grade.y + u_grade.z;
  o_col = vec4(pow(clamp(c, 0.0, 1.0), vec3(u_grade.w)), 1.0);
}
