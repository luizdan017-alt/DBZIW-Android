#version 450
#extension GL_GOOGLE_include_directive : require
/* Fragment shader do GS (k_fs_var do gs_gles.c). Variantes por constantes de especializacao no lugar dos #if.
 * Tudo em precisao cheia: o OpenGL do Vita usa mediump/half (otimizacao daquele aparelho); aqui isso so custaria exatidao. */
layout(constant_id = 0) const bool TEX = false;
layout(constant_id = 1) const int TFX = 0;
layout(constant_id = 2) const bool TCC = false;
layout(constant_id = 3) const bool FOG = false;
layout(constant_id = 4) const bool ATE = false;
layout(constant_id = 5) const int BOX = 0;
layout(constant_id = 6) const bool FIX = false;
layout(constant_id = 7) const bool PREMUL = false;
layout(constant_id = 8) const bool SHARP = false;
layout(constant_id = 9) const bool MIPB = false;
layout(constant_id = 10) const float MIPBIAS = -1.0;
layout(location = 0) in vec3 v_tc;
layout(location = 1) in vec4 v_col;
layout(location = 2) in float v_fog;
layout(location = 3) in vec4 v_box;
layout(set = 0, binding = 0) uniform sampler2D u_tex;
layout(location = 0) out vec4 o_col;
#include "gs_slots.glsl"
void main() {
    vec4 col = v_col;
    vec4 c;
    if (TEX) {
        vec4 tx;
        if (BOX == 1 && SHARP) {
            vec2 tsz = u_tsz;
            vec2 sp = v_tc.xy * tsz;
            vec2 sc = floor(sp + 0.5);
            vec2 sfw = max(abs(dFdx(sp)) + abs(dFdy(sp)), vec2(0.001, 0.001));
            vec2 sq = (sc + clamp((sp - sc) / sfw, -0.5, 0.5)) / tsz;
            tx = texture(u_tex, clamp(sq, v_box.xy, v_box.zw));
        } else if (BOX == 1) {
            tx = texture(u_tex, clamp(v_tc.xy, v_box.xy, v_box.zw));
        } else if (BOX == 3) {
            tx = texture(u_tex, v_tc.xy);
        } else if (BOX == 2 && MIPB) {
            tx = texture(u_tex, v_tc.xy / v_tc.z, MIPBIAS);
        } else if (BOX == 2) {
            tx = texture(u_tex, v_tc.xy / v_tc.z);
        } else {
            tx = texture(u_tex, clamp(v_tc.xy / v_tc.z, v_box.xy, v_box.zw));
        }
        if (TFX == 0) {
            c = TCC ? tx * col : vec4(tx.rgb * col.rgb, col.a);
        } else if (TFX == 1) {
            c = TCC ? vec4(tx.rgb, tx.a * 1.9921875) : vec4(tx.rgb, col.a);
        } else {
            c.rgb = tx.rgb * col.rgb + col.a;
            if (TCC && TFX == 2) c.a = (tx.a + col.a) * 1.9921875;
            else if (TCC) c.a = tx.a * 1.9921875;
            else c.a = col.a * 1.9921875;
        }
    } else {
        c = col;
    }
    if (FOG) c.rgb = mix(u_fog.rgb, c.rgb, v_fog);
    if (ATE) {
        float ax = c.a * 128.0 + 0.5;
        if (u_atv.z * (ax - u_atv.x) * (u_atv.y - ax) < 0.0) discard;
    }
    if (FIX) c.a = u_fix;
    if (PREMUL) c.rgb *= min(c.a, 1.0);
    o_col = min(c, vec4(1.0));
}
