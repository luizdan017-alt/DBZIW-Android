#version 450
#extension GL_GOOGLE_include_directive : require
/* Vertex shader dos vertices nativos (NV) do GS (k_vs_nat do gs_gles.c). NATK de 1 a 8, VTEX, VFOG, VBOX, ZJIT por especializacao. */
layout(constant_id = 0) const bool VTEX = false;
layout(constant_id = 1) const bool VFOG = false;
layout(constant_id = 2) const bool VBOX = false;
layout(constant_id = 3) const int NATK = 1;
layout(constant_id = 4) const float ZJIT = 0.0;   /* 0 = desligado (so para diagnostico) */
layout(constant_id = 5) const bool ZTO = false;
layout(location = 0) in vec4 a_pos;
layout(location = 1) in vec4 a_tc;
layout(location = 2) in vec4 a_col;
layout(location = 0) out vec3 v_tc;
layout(location = 1) out vec4 v_col;
layout(location = 2) out float v_fog;
layout(location = 3) out vec4 v_box;
#include "gs_slots.glsl"
void main() {
    vec2 nk = u_nk;
    vec4 p;
    if (NATK == 5) {
        vec3 e = a_pos.xyz + a_col.xyz * nk.x;
        p = u_m3 * a_pos.w + u_m0 * e.x + u_m1 * e.y + u_m2 * e.z;
    } else {
        p = u_m0 * a_pos.x + u_m1 * a_pos.y + u_m2 * a_pos.z + u_m3 * a_pos.w;
    }
    if (NATK == 4) p.xy = p.xy * p.w;
    if (ZJIT != 0.0) p.w = p.w * (1.0 + ZJIT * (fract(sin(dot(a_pos.xyz, vec3(12.9898, 78.233, 37.719))) * 43758.5453) - 0.5));
    float w = p.w;
    float cz = p.z * u_ofs.z - w * u_ofs.w;
    float cx = (p.x - u_ofs.x * w) * u_xy.x - w;
    float cy = (p.y - u_ofs.y * w) * u_xy.y - w;
    gl_Position = vec4(cx, cy, ZTO ? cz : (cz + w) * 0.5, w);
    gl_PointSize = 1.0;
    v_tc = vec3(0.0);
    v_fog = 0.0;
    v_box = vec4(0.0);
    if (VTEX) {
        vec3 q3;
        if (NATK == 2) q3 = vec3(clamp((dot(u_l0, a_col) + 1.0) * nk.x, 0.0, 1.0), nk.y, 1.0);
        else if (NATK == 8) {
            vec4 pt = u_l0 * a_pos.x + u_l1 * a_pos.y + u_l2 * a_pos.z + u_l3 * a_pos.w;
            q3 = vec3(pt.x, pt.y, pt.z == 0.0 ? 1.0 : pt.z);
        } else if (NATK == 7) q3 = vec3(a_tc.x + nk.x, a_tc.y + nk.y, a_tc.z == 0.0 ? 1.0 : a_tc.z);
        else q3 = vec3(a_tc.x, a_tc.y, a_tc.z == 0.0 ? 1.0 : a_tc.z);
        vec3 tc = vec3(q3.x * u_tscale.x, q3.y * u_tscale.y + q3.z * u_tscale.z, q3.z);
        v_tc = u_hv > 1.5 ? tc : tc * w;
    }
    if (NATK == 3 || NATK == 6 || NATK == 7) {
        vec4 c = floor(a_col * u_nc);
        v_col = (c - 256.0 * floor(c / 256.0)) * (1.0 / 255.0) * u_cmul;
    } else {
        v_col = u_nc * u_cmul;
    }
    if (VFOG) {
        if (NATK == 6) v_fog = floor(max(min((u_l0.w - w) * u_l0.z, u_l0.x), u_l0.y)) * (1.0 / 255.0);
        else v_fog = u_nfog;
    }
    if (VBOX) v_box = vec4(-65536.0, -65536.0, 65536.0, 65536.0);
}
