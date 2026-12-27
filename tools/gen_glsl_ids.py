#!/usr/bin/env python3
"""Gera native/vk/gs_glsl_ids.h: o hash (FNV-1a 64) do CORPO de cada shader GLSL do gs_gles.c (o texto depois das linhas '#...' de prefixo) e o
tipo do SPIR-V correspondente. A camada GL-sobre-Vulkan (vkgl.c) identifica assim o programa que o jogo cria. Se alguem mudar um shader no
gs_gles.c, o hash deixa de bater e a camada recusa o programa (o jogo volta ao OpenGL): rode este gerador de novo e portr a mudanca ao GLSL 450.
Uso: python3 tools/gen_glsl_ids.py <pasta com os k_*.glsl (tools/extract_gs_glsl.py)>"""
import os, sys
KINDS = [('k_vs', 'VKGL_VS_GENERAL'), ('k_vs_nat', 'VKGL_VS_NAT'), ('k_blit_vs', 'VKGL_VS_BLIT'), ('k_fs_var', 'VKGL_FS_VAR'), ('k_fs', 'VKGL_FS_UBER'),
         ('k_blit_fs', 'VKGL_FS_BLIT'), ('k_copy_fs', 'VKGL_FS_COPY'), ('k_grade_fs', 'VKGL_FS_GRADE'), ('k_grade_lin_fs', 'VKGL_FS_GRADE_LIN'),
         ('k_defl_fs', 'VKGL_FS_DEFL'), ('k_defl_grade_fs', 'VKGL_FS_DEFL_GRADE')]

def body(text):
    """O texto a partir da primeira linha que nao comeca com '#' (as linhas de prefixo: #define, #extension)."""
    lines = text.split('\n')
    i = 0
    while i < len(lines) and (lines[i].lstrip().startswith('#') or not lines[i].strip()):
        i += 1
    return '\n'.join(lines[i:])

def norm(s):
    """Os qualificadores de precisao nao entram no hash: o Vulkan usa sempre precisao cheia, e o jogo ou um teste podem trocar mediump/highp."""
    import re
    return re.sub(r'\b(lowp|mediump|highp)\b', '', s)

def fnv(s):
    s = norm(s)
    h = 1469598103934665603
    for b in s.encode():
        h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return h

d = sys.argv[1]
out = ['/* gs_glsl_ids.h - GERADO por tools/gen_glsl_ids.py. Nao editar. */', '#ifndef GS_GLSL_IDS_H', '#define GS_GLSL_IDS_H', '#include <stdint.h>',
       'enum { ' + ', '.join(k for _, k in KINDS) + ', VKGL_KIND_COUNT };', 'static const struct { uint64_t hash; int kind; } vkgl_glsl_ids[] = {']
for n, k in KINDS:
    out.append('    {0x%016xull, %s},   /* %s */' % (fnv(body(open(os.path.join(d, n + '.glsl')).read())), k, n))
out += ['};', '#endif', '']
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'native', 'vk')
if len(sys.argv) > 3 and sys.argv[2] == '--check':   # so confere: os shaders do jogo sao os que o SPIR-V embutido cobre?
    sys.exit(0 if open(sys.argv[3]).read().rstrip('\n') == '\n'.join(out).rstrip('\n') else 1)
open(os.path.join(root, 'gs_glsl_ids.h'), 'w').write('\n'.join(out))
print(len(KINDS), 'shaders')
