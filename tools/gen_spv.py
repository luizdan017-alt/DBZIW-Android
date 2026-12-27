#!/usr/bin/env python3
"""Compila os shaders GLSL do GS (native/vk/shaders/gs*.vert/.frag) para SPIR-V com o glslangValidator e gera native/vk/gs_spv.h.
Roda no computador (o Termux nao tem glslang): `python3 tools/gen_spv.py` na raiz do projeto. Valida com o spirv-val se existir."""
import os, struct, subprocess, sys
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'native', 'vk')
sh = os.path.join(root, 'shaders')
out = ['/* gs_spv.h - SPIR-V do GS no Vulkan, GERADO por tools/gen_spv.py a partir de native/vk/shaders/gs*.vert/.frag (glslangValidator, vulkan1.1).\n   Nao editar a mao: mude o GLSL e rode o gerador. */\n#ifndef GS_SPV_H\n#define GS_SPV_H\n#include <stdint.h>\n#include <stddef.h>\n']
SHADERS = [('gs_vert', 'gs.vert'), ('gs_nat_vert', 'gs_nat.vert'), ('gs_blit_vert', 'gs_blit.vert'), ('gs_frag', 'gs.frag'), ('gs_uber_frag', 'gs_uber.frag'),
           ('gs_blit_frag', 'gs_blit.frag'), ('gs_copy_frag', 'gs_copy.frag'), ('gs_grade_frag', 'gs_grade.frag'), ('gs_grade_lin_frag', 'gs_grade_lin.frag'),
           ('gs_defl_frag', 'gs_defl.frag'), ('gs_defl_grade_frag', 'gs_defl_grade.frag')]
for n, f in SHADERS:
    spv = os.path.join(sh, f + '.spv')
    subprocess.check_call(['glslangValidator', '-V', '--target-env', 'vulkan1.1', '-I' + sh, '-o', spv, os.path.join(sh, f)], stdout=subprocess.DEVNULL)
    try:
        subprocess.check_call(['spirv-val', '--target-env', 'vulkan1.1', spv])
    except FileNotFoundError:
        pass
    d = open(spv, 'rb').read(); assert len(d) % 4 == 0
    w = struct.unpack('<%dI' % (len(d) // 4), d)
    out.append('static const uint32_t %s_spv[] = {\n' % n + ',\n'.join(','.join('0x%08x' % x for x in w[i:i + 8]) for i in range(0, len(w), 8)) + '\n};\nstatic const size_t %s_spv_size = %d;\n' % (n, len(d)))
out.append('#endif\n')
open(os.path.join(root, 'gs_spv.h'), 'w').write('\n'.join(out))
print('gs_spv.h gerado')
