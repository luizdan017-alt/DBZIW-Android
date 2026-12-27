/* Compara iw_copy_scaled (tools/copy_scaled.inc) com o laco original do gs_gles.c, byte a byte, em milhares de casos
 * aleatorios (escalas de 0.5 a 4, origens dentro e fora do retangulo) e mede a velocidade. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../../tools/copy_scaled.inc"
static uint32_t *orig(const uint32_t *pix, int w, int h, int ox, int oy, int x0, int y0, int sw, int sh, float rsx, float rsy) {
    uint32_t *px = malloc((size_t)sw * sh * 4);
    for (int yy = 0; yy < sh; yy++) {
        int sy = (int)((float)(yy + y0) / rsy) - oy;
        sy = sy < 0 ? 0 : sy >= h ? h - 1 : sy;
        for (int xx = 0; xx < sw; xx++) {
            int sx = (int)((float)(xx + x0) / rsx) - ox;
            sx = sx < 0 ? 0 : sx >= w ? w - 1 : sx;
            px[yy * sw + xx] = pix[sy * w + sx];
        }
    }
    return px;
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
int main(void) {
    srand(12345);
    int bad = 0, n = 0;
    uint32_t *pix = malloc(1024 * 1024 * 4);
    for (int i = 0; i < 1024 * 1024; i++) pix[i] = (uint32_t)rand() * 2654435761u;
    for (int t = 0; t < 20000; t++) {
        int w = 1 + rand() % 512, h = 1 + rand() % 448, ox = rand() % 512, oy = rand() % 448;
        float rsx = 0.5f + (rand() % 3501) / 1000.0f, rsy = 0.5f + (rand() % 3501) / 1000.0f;
        int x0 = (int)(ox * rsx) - (rand() % 3), y0 = (int)(oy * rsy) - (rand() % 3);
        int sw = 1 + rand() % (int)(w * rsx + 4), sh = 1 + rand() % (int)(h * rsy + 4);
        if (sw > 2048) sw = 2048;
        if (sh > 2048) sh = 2048;
        uint32_t *a = orig(pix, w, h, ox, oy, x0, y0, sw, sh, rsx, rsy);
        uint32_t *b = iw_copy_scaled(pix, w, h, ox, oy, x0, y0, sw, sh, rsx, rsy);
        if (!b || memcmp(a, b, (size_t)sw * sh * 4)) { if (bad++ < 5) printf("DIFERENTE: w=%d h=%d ox=%d oy=%d x0=%d y0=%d sw=%d sh=%d rsx=%f rsy=%f\n", w, h, ox, oy, x0, y0, sw, sh, rsx, rsy); }
        free(a);
        n++;
    }
    printf("[%s] %d casos aleatorios, %d diferencas\n", bad ? "FALHA" : "OK", n, bad);
    if (iw_copy_scaled(pix, 0, 4, 0, 0, 0, 0, 4, 4, 1.f, 1.f) || iw_copy_scaled(pix, 4, 4, 0, 0, 0, 0, 0, 4, 1.f, 1.f)) { printf("[FALHA] tamanhos invalidos deveriam dar NULL\n"); bad++; } else printf("[OK] retangulo vazio devolve NULL\n");
    /* velocidade: 256x224 -> escala 1.875 x 1.214 (960x544) e 3.75 (1920x1088), 2000 copias */
    float sc[2][2] = {{1.875f, 1.2143f}, {3.75f, 2.4286f}};
    for (int k = 0; k < 2; k++) {
        int w = 256, h = 224, sw = (int)(w * sc[k][0]), sh = (int)(h * sc[k][1]);
        volatile uint32_t sink = 0;
        double t0 = now(); for (int r = 0; r < 2000; r++) { uint32_t *a = orig(pix, w, h, 0, 0, 0, 0, sw, sh, sc[k][0], sc[k][1]); sink += a[r % (sw * sh)]; free(a); }
        double t1 = now(); for (int r = 0; r < 2000; r++) { uint32_t *b = iw_copy_scaled(pix, w, h, 0, 0, 0, 0, sw, sh, sc[k][0], sc[k][1]); sink += b[r % (sw * sh)]; }
        double t2 = now();
        printf("velocidade %dx%d -> %dx%d: original %.3f ms/copia, nova %.3f ms/copia (%.1fx)\n", w, h, sw, sh, (t1 - t0) * 0.5, (t2 - t1) * 0.5, (t1 - t0) / (t2 - t1));
    }
    printf(bad ? "RESULTADO: FALHOU\n" : "RESULTADO: TUDO CERTO\n");
    return bad != 0;
}
