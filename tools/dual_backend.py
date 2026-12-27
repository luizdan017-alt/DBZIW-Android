#!/usr/bin/env python3
"""Poe o renderizador compilado DUAS vezes (OpenGL e Vulkan) na mesma biblioteca.

  gen <pasta_saida> <objetos da compilacao de sondagem...>
      le os simbolos globais definidos e gera:
        iw_glb.h / iw_vkb.h   renomeiam as FUNCOES para glb_* / vkb_* (usar com -include)
        iw_dispatch.S         trampolins com os nomes originais, que saltam pela tabela do backend escolhido
        iw_dispatch.c         iw_gpu_select_vulkan()
        iw_data.txt           as VARIAVEIS globais (ficam com o nome original, uma so para os dois)
  weaken <iw_data.txt> <objetos do Vulkan...>
      marca essas variaveis como fracas nos objetos do Vulkan: na ligacao vale a definicao do objeto OpenGL, e os dois
      backends (e o resto do jogo, que le e escreve algumas delas) usam a mesma.
"""
import os, struct, sys

def symbols(path):
    """[(nome, indice_na_tabela, binding, tipo, secao, deslocamento_da_entrada)] dos simbolos de um ELF64 LE relocavel"""
    d = open(path, 'rb').read()
    if d[:6] != b'\x7fELF\x02\x01':
        sys.exit('dual_backend: %s nao e um ELF64 little-endian' % path)
    shoff = struct.unpack_from('<Q', d, 0x28)[0]
    shentsize, shnum = struct.unpack_from('<HH', d, 0x3A)
    secs = [struct.unpack_from('<IIQQQQIIQQ', d, shoff + i * shentsize) for i in range(shnum)]
    out = []
    for s in secs:
        if s[1] != 2:   # SHT_SYMTAB
            continue
        off, size, link, ent = s[4], s[5], s[6], s[9]
        stroff = secs[link][4]
        for i in range(size // ent):
            e = off + i * ent
            nm, info, other, shndx = struct.unpack_from('<IBBH', d, e)
            end = d.index(b'\0', stroff + nm)
            out.append((d[stroff + nm:end].decode(), i, info >> 4, info & 15, shndx, e))
    return out

def defined_globals(objs):
    funcs, data = set(), set()
    for o in objs:
        for name, _, bind, typ, shndx, _ in symbols(o):
            if bind != 1 or shndx == 0 or not name:
                continue
            (funcs if typ == 2 else data).add(name)
    return sorted(funcs), sorted(data)

def gen(out, objs):
    funcs, data = defined_globals(objs)
    if not funcs or 'GsGpu_Init' not in funcs:
        sys.exit('dual_backend: GsGpu_Init nao esta entre os %d simbolos de funcao' % len(funcs))
    os.makedirs(out, exist_ok=True)
    for pre in ('glb', 'vkb'):
        with open(os.path.join(out, 'iw_%s.h' % pre), 'w') as f:
            f.write('/* GERADO por tools/dual_backend.py */\n')
            f.writelines('#define %s %s_%s\n' % (n, pre, n) for n in funcs)
    with open(os.path.join(out, 'iw_dispatch.S'), 'w') as f:
        f.write('/* GERADO por tools/dual_backend.py */\n\t.text\n')
        for i, n in enumerate(funcs):
            f.write('\t.p2align 2\n\t.globl %s\n\t.hidden %s\n\t.type %s,%%function\n%s:\n' % (n, n, n, n))
            f.write('#if defined(__aarch64__)\n\tadrp x16, iw_gpu_tab+%d\n\tldr x16, [x16, :lo12:iw_gpu_tab+%d]\n\tbr x16\n' % (8 * i, 8 * i))
            f.write('#elif defined(__x86_64__)\n\tjmpq *iw_gpu_tab+%d(%%rip)\n' % (8 * i))
            f.write('#else\n#error arquitetura sem trampolim\n#endif\n\t.size %s, .-%s\n' % (n, n))
        for sect, label, pre in (('.data', 'iw_gpu_tab', 'glb'), ('.section .data.rel.ro,"aw"', 'iw_gpu_tab_vk', 'vkb')):
            f.write('\t%s\n\t.p2align 3\n\t.globl %s\n\t.hidden %s\n%s:\n' % (sect, label, label, label))
            f.writelines('\t.quad %s_%s\n' % (pre, n) for n in funcs)
        f.write('\t.section .note.GNU-stack,"",%progbits\n')
    with open(os.path.join(out, 'iw_dispatch.c'), 'w') as f:
        f.write('/* GERADO por tools/dual_backend.py */\n#include <string.h>\n'
                '__attribute__((visibility("hidden"))) extern void *iw_gpu_tab[];\n'
                '__attribute__((visibility("hidden"))) extern void *const iw_gpu_tab_vk[];\n'
                '/* chamar ANTES de GsGpu_Init (nenhuma outra thread usando o renderizador) */\n'
                'void iw_gpu_select_vulkan(void) { memcpy(iw_gpu_tab, iw_gpu_tab_vk, %d * sizeof(void *)); }\n' % len(funcs))
    open(os.path.join(out, 'iw_data.txt'), 'w').write(''.join(n + '\n' for n in data))
    print('dual_backend: %d funcoes despachadas, %d variaveis compartilhadas' % (len(funcs), len(data)))

def weaken(listfile, objs):
    want = set(open(listfile).read().split())
    seen = set()
    for o in objs:
        syms = symbols(o)
        d = bytearray(open(o, 'rb').read())
        for name, _, bind, typ, shndx, e in syms:
            if name in want and bind == 1 and shndx != 0:
                d[e + 4] = (2 << 4) | typ   # STB_WEAK
                seen.add(name)
        open(o, 'wb').write(d)
    if want - seen:
        sys.exit('dual_backend: variaveis que nao estao nos objetos do Vulkan: ' + ' '.join(sorted(want - seen)[:8]))
    print('dual_backend: %d variaveis fracas nos objetos do Vulkan' % len(seen))

if __name__ == '__main__':
    if len(sys.argv) >= 4 and sys.argv[1] == 'gen':
        gen(sys.argv[2], sys.argv[3:])
    elif len(sys.argv) >= 4 and sys.argv[1] == 'weaken':
        weaken(sys.argv[2], sys.argv[3:])
    else:
        sys.exit(__doc__)
