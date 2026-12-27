#!/usr/bin/env python3
"""Extrai do gs_gles.c os shaders GLSL do backend OpenGL ES (k_vs, k_vs_nat, k_fs_var, ...) para arquivos .glsl, a referencia do teste diferencial
(dev/tests/gs_shader_diff.c). Uso: python3 tools/extract_gs_glsl.py <caminho do gs_gles.c> <pasta de saida>"""
import os, re, sys
src = open(sys.argv[1], encoding='utf-8', errors='replace').read()
out = sys.argv[2]
os.makedirs(out, exist_ok=True)
names = re.findall(r'static const char \*(k_\w+)\s*=', src)
for n in names:
    m = re.search(r'static const char \*' + n + r'\s*=\s*((?:\s*(?:/\*.*?\*/)?\s*"(?:[^"\\]|\\.)*"\s*)+);', src, re.S)
    if not m:
        continue
    parts = re.findall(r'"((?:[^"\\]|\\.)*)"', re.sub(r'/\*.*?\*/', '', m.group(1), flags=re.S))
    open(os.path.join(out, n + '.glsl'), 'w').write(''.join(p.encode().decode('unicode_escape') for p in parts))
print(len(names), 'shaders em', out)
