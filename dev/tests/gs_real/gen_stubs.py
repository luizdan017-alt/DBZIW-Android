#!/usr/bin/env python3
"""Gera stubs.c para o que os objetos do jogo referenciam e o harness nao define (funcoes devolvem 0; variaveis zeradas)."""
import subprocess, sys, re
def nm(a, o): return [l.split()[-1] for l in subprocess.check_output(['llvm-nm', a, o]).decode().splitlines() if l.split()]
objs = sys.argv[2:]
defined, undef, called = set(), set(), set()
for o in objs:
    defined |= set(nm('--defined-only', o))
    undef |= set(nm('-u', o))
    for l in subprocess.check_output(['llvm-readelf', '-r', '--wide', o]).decode().splitlines():
        p = l.split()
        if len(p) > 4 and 'PLT32' in p[2]: called.add(p[4])
libc = set()   # nunca substituir o que a libc/libm ja exportam
for lib in ('libc.so.6', 'libm.so.6'):
    path = subprocess.check_output(['clang', '-print-file-name=' + lib]).decode().strip()
    if '/' not in path: path = '/lib/x86_64-linux-gnu/' + lib
    for l in subprocess.check_output(['llvm-nm', '-D', '--defined-only', path]).decode().splitlines():
        libc.add(l.split()[-1].split('@')[0])
need = sorted(s for s in undef - defined if s not in libc and not re.match(r'(gl|egl|pthread_|vk|_GLOBAL|__)', s))
with open(sys.argv[1], 'w') as f:
    for s in need:
        f.write('long %s() { return 0; }\n' % s if s in called else '__attribute__((aligned(16))) char %s[1 << 16];\n' % s)
print('stubs:', len(need))
