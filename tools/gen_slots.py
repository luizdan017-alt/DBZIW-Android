#!/usr/bin/env python3
"""Tabela unica dos uniforms do GS no Vulkan: cada uniform GLSL do gs_gles.c (por nome) ocupa um slot vec4 do bloco GsU. Gera
native/vk/gs_slots.h (C: indices e tabela de nomes) e native/vk/shaders/gs_slots.glsl (GLSL: o bloco e os apelidos).
Rode: python3 tools/gen_slots.py  (depois tools/gen_spv.py)."""
import os
# (nome, componentes)
SLOTS = [("u_ofs", 4), ("u_cmul", 4), ("u_fog", 4), ("u_tscale", 3), ("u_hv", 1), ("u_xy", 2), ("u_tsz", 2), ("u_atv", 3), ("u_fix", 1),
         ("u_m0", 4), ("u_m1", 4), ("u_m2", 4), ("u_m3", 4), ("u_nc", 4), ("u_l0", 4), ("u_l1", 4), ("u_l2", 4), ("u_l3", 4), ("u_nk", 2), ("u_nfog", 1),
         ("u_textured", 1), ("u_tfx", 1), ("u_tcc", 1), ("u_ate", 1), ("u_atst", 1), ("u_aref", 1),
         ("u_grade", 4), ("u_r0", 4), ("u_r1", 4), ("u_r2", 4), ("u_dv", 1), ("u_a", 1)]
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'native', 'vk')
n = len(SLOTS)
h = ['/* gs_slots.h - GERADO por tools/gen_slots.py. Nao editar. Um slot vec4 por uniform GLSL do gs_gles.c. */', '#ifndef GS_SLOTS_H', '#define GS_SLOTS_H',
     '#define VKGS_NSLOTS %d' % n, 'typedef struct { const char *name; int comps; } VkgsSlotDef;', 'static const VkgsSlotDef vkgs_slot_defs[VKGS_NSLOTS] = {']
h += ['    {"%s", %d},' % (a, b) for a, b in SLOTS]
h += ['};', 'enum {'] + ['    VKGS_S_%s = %d,' % (a.upper(), i) for i, (a, b) in enumerate(SLOTS)] + ['};', '#endif', '']
open(os.path.join(root, 'gs_slots.h'), 'w').write('\n'.join(h))
g = ['// gs_slots.glsl - GERADO por tools/gen_slots.py. Nao editar.',
     '// Todos os uniforms do GS num bloco unico (conjunto 1, binding 0, deslocamento dinamico). Cada um e um slot vec4;',
     '// os apelidos abaixo deixam o GLSL com os mesmos nomes e tipos do gs_gles.c.',
     'layout(set = 1, binding = 0, std140) uniform GsU { vec4 S[%d]; };' % n]
for i, (a, b) in enumerate(SLOTS):
    sw = {1: 'S[%d].x' % i, 2: 'S[%d].xy' % i, 3: 'S[%d].xyz' % i, 4: 'S[%d]' % i}[b]
    ty = {1: 'float', 2: 'vec2', 3: 'vec3', 4: 'vec4'}[b]
    g.append('#define %s %s' % (a, sw))
g.append('')
open(os.path.join(root, 'shaders', 'gs_slots.glsl'), 'w').write('\n'.join(g))
print('slots:', n)
