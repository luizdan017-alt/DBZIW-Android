#version 450
#extension GL_GOOGLE_include_directive : require
/* Vertex shader geral do GS (k_vs do gs_gles.c). Variantes por constantes de especializacao: VTEX, VFOG, VBOX; ZTO. */
layout(constant_id = 0) const bool VTEX = false;
layout(constant_id = 1) const bool VFOG = false;
layout(constant_id = 2) const bool VBOX = false;
layout(constant_id = 5) const bool ZTO = false;   /* GL_EXT_clip_control ZERO_TO_ONE ligado: z/w ja e a profundidade em [0, 1] (o caso nativo do Vulkan) */
layout(location = 0) in vec4 a_pos;
layout(location = 1) in vec3 a_tc;
layout(location = 2) in vec4 a_col;
layout(location = 3) in vec2 a_fog;
layout(location = 4) in vec4 a_box;
layout(location = 0) out vec3 v_tc;
layout(location = 1) out vec4 v_col;
layout(location = 2) out float v_fog;
layout(location = 3) out vec4 v_box;
#include "gs_slots.glsl"
void main() {
    float w = u_hv > 0.5 ? a_pos.w : 1.0;
    float cz = a_pos.z * u_ofs.z - w * u_ofs.w;
    float cx = (a_pos.x - u_ofs.x * w) * u_xy.x - w;
    float cy = (a_pos.y - u_ofs.y * w) * u_xy.y - w;
    /* O GL classico leva z de [-w, w] a profundidade [0, 1]; o Vulkan espera z em [0, w] (e com ZERO_TO_ONE o proprio jogo ja o entrega assim).
       O y NAO e invertido: a linha 0 de um alvo e a mesma do OpenGL (y de NDC = -1), e as texturas de alvos continuam valendo. */
    gl_Position = vec4(cx, cy, ZTO ? cz : (cz + w) * 0.5, w);
    gl_PointSize = 1.0;
    v_tc = vec3(0.0);
    v_fog = 0.0;
    v_box = vec4(0.0);
    if (VTEX) {
        vec3 tc = vec3(a_tc.x * u_tscale.x, a_tc.y * u_tscale.y + a_tc.z * u_tscale.z, a_tc.z);
        v_tc = u_hv > 1.5 ? tc : tc * w;
    }
    v_col = a_col * u_cmul;
    if (VFOG) v_fog = a_fog.x;
    if (VBOX) {
        vec2 b0 = vec2(a_box.x * u_tscale.x, a_box.y * u_tscale.y + u_tscale.z);
        vec2 b1 = vec2(a_box.z * u_tscale.x, a_box.w * u_tscale.y + u_tscale.z);
        v_box = a_fog.y > 0.5 ? vec4(min(b0, b1), max(b0, b1)) : vec4(-65536.0, -65536.0, 65536.0, 65536.0);
    }
}
