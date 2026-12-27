/* yuv.h - quadro YUV 4:2:0 do decodificador (BT.601, faixa limitada) para RGBA. */
#ifndef IW_YUV_H
#define IW_YUV_H
#include <stddef.h>
#include <stdint.h>

static inline uint8_t yuv_clip(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

/* y/u/v: inicio de cada plano; ystride/cstride: bytes por linha; cstep: 2 = U e V intercalados (NV12), 1 = planos separados */
static inline void yuv_to_rgba(uint8_t *out, int w, int h, const uint8_t *y, int ystride, const uint8_t *u, const uint8_t *v, int cstride, int cstep) {
    for (int j = 0; j < h; j++) {
        const uint8_t *py = y + (size_t)j * ystride, *pu = u + (size_t)(j / 2) * cstride, *pv = v + (size_t)(j / 2) * cstride;
        uint8_t *d = out + (size_t)j * w * 4;
        for (int i = 0; i < w; i++) {
            int c = 298 * (py[i] - 16) + 128, D = pu[(i / 2) * cstep] - 128, E = pv[(i / 2) * cstep] - 128;
            d[0] = yuv_clip((c + 409 * E) >> 8);
            d[1] = yuv_clip((c - 100 * D - 208 * E) >> 8);
            d[2] = yuv_clip((c + 516 * D) >> 8);
            d[3] = 255;
            d += 4;
        }
    }
}
#endif
