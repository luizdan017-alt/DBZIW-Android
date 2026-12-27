#!/usr/bin/env python3
"""Nivel da CPU: depois que o jogo calcula o nivel da IA de um lutador (0 a 15, byte +0x17 em 0x54FF00 + i*0xB8, funcao 0x26EC50,
instrucao 0x26EEBC) e antes de escolher o bloco de parametros desse nivel, passa o valor por iw_cpu_level().
uso: patch_ai.py <pasta gen-usa>"""
import glob, os, sys
old = 'L_26eebc:;\n  SB(m, (r17 + 0x17u), r2);\n'
new = 'L_26eebc:;\n  { extern unsigned iw_cpu_level(unsigned, unsigned); r2 = iw_cpu_level(r17, r2); }\n  SB(m, (r17 + 0x17u), r2);\n'
total = 0
for f in glob.glob(os.path.join(sys.argv[1], 'code_*.c')):
    s = open(f).read()
    n = s.count(old)
    if n:
        open(f, 'w').write(s.replace(old, new))
        total += n
if not total:
    sys.exit('patch_ai: nao achei a instrucao 0x26eebc no codigo gerado')
print('nivel da CPU: %d copia(s) da funcao ajustadas' % total)
