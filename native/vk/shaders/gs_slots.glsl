// gs_slots.glsl - GERADO por tools/gen_slots.py. Nao editar.
// Todos os uniforms do GS num bloco unico (conjunto 1, binding 0, deslocamento dinamico). Cada um e um slot vec4;
// os apelidos abaixo deixam o GLSL com os mesmos nomes e tipos do gs_gles.c.
layout(set = 1, binding = 0, std140) uniform GsU { vec4 S[32]; };
#define u_ofs S[0]
#define u_cmul S[1]
#define u_fog S[2]
#define u_tscale S[3].xyz
#define u_hv S[4].x
#define u_xy S[5].xy
#define u_tsz S[6].xy
#define u_atv S[7].xyz
#define u_fix S[8].x
#define u_m0 S[9]
#define u_m1 S[10]
#define u_m2 S[11]
#define u_m3 S[12]
#define u_nc S[13]
#define u_l0 S[14]
#define u_l1 S[15]
#define u_l2 S[16]
#define u_l3 S[17]
#define u_nk S[18].xy
#define u_nfog S[19].x
#define u_textured S[20].x
#define u_tfx S[21].x
#define u_tcc S[22].x
#define u_ate S[23].x
#define u_atst S[24].x
#define u_aref S[25].x
#define u_grade S[26]
#define u_r0 S[27]
#define u_r1 S[28]
#define u_r2 S[29]
#define u_dv S[30].x
#define u_a S[31].x
