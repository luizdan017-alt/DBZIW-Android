#version 450
#extension GL_GOOGLE_include_directive : require
/* Fragment shader geral (k_fs do gs_gles.c): as escolhas por uniform em tempo de execucao, para qualquer estado. */
layout(location = 0) in vec3 v_tc;
layout(location = 1) in vec4 v_col;
layout(location = 2) in float v_fog;
layout(location = 3) in vec4 v_box;
layout(set = 0, binding = 0) uniform sampler2D u_tex;
layout(location = 0) out vec4 o_col;
#include "gs_slots.glsl"
void main() {
    vec4 c = v_col;
    if (u_textured > 0.5) {
        vec4 tx = texture(u_tex, clamp(v_tc.xy / v_tc.z, v_box.xy, v_box.zw));
        if (u_tfx < 0.5) { c.rgb = tx.rgb * v_col.rgb; c.a = u_tcc > 0.5 ? tx.a * v_col.a : v_col.a; }
        else if (u_tfx < 1.5) { c.rgb = tx.rgb; c.a = u_tcc > 0.5 ? tx.a * 1.9921875 : v_col.a; }
        else if (u_tfx < 2.5) { c.rgb = tx.rgb * v_col.rgb + v_col.a; c.a = (u_tcc > 0.5 ? tx.a + v_col.a : v_col.a) * 1.9921875; }
        else { c.rgb = tx.rgb * v_col.rgb + v_col.a; c.a = (u_tcc > 0.5 ? tx.a : v_col.a) * 1.9921875; }
    }
    if (u_fog.w > 0.5) c.rgb = mix(u_fog.rgb, c.rgb, v_fog);
    if (u_ate > 0.5) {
        float a = floor(c.a * 128.0 + 0.5);
        bool keep = true;
        if (u_atst < 0.5) keep = false;
        else if (u_atst < 1.5) keep = true;
        else if (u_atst < 2.5) keep = a < u_aref;
        else if (u_atst < 3.5) keep = a <= u_aref;
        else if (u_atst < 4.5) keep = a == u_aref;
        else if (u_atst < 5.5) keep = a >= u_aref;
        else if (u_atst < 6.5) keep = a > u_aref;
        else keep = a != u_aref;
        if (!keep) discard;
    }
    if (u_fix >= 0.0) c.a = u_fix;
    o_col = clamp(c, 0.0, 1.0);
}
