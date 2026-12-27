#!/usr/bin/env python3
"""Compara dois quadros RGBA 960x544 (OpenGL x Vulkan). Passa se quase tudo difere no maximo 2 niveis (arredondamento) e no maximo
16 pixels diferem mais (pontas de linhas: as regras de rasterizacao do GL e do Vulkan nao sao identicas)."""
import sys
a, b = open(sys.argv[1], 'rb').read(), open(sys.argv[2], 'rb').read()
assert len(a) == len(b) == 960 * 544 * 4
h = [0] * 3
for i in range(0, len(a), 4):
    m = max(abs(a[i] - b[i]), abs(a[i + 1] - b[i + 1]), abs(a[i + 2] - b[i + 2]))
    h[0 if m == 0 else 1 if m <= 2 else 2] += 1
lit = sum(1 for i in range(0, len(a), 4) if a[i] or a[i + 1] or a[i + 2])
print('GL x Vulkan: iguais %d | ate 2 niveis %d | mais que 2: %d | pixels com imagem %d' % (h[0], h[1], h[2], lit))
sys.exit(0 if h[2] <= 16 and lit > 100000 else 1)
