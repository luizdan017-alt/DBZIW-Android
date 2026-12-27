/* yuv_to_rgba: cores conhecidas em NV12 e em planos separados, com stride maior que a largura */
#include <stdio.h>
#include <string.h>
#include "video/yuv.h"
static int near3(const uint8_t *p, int r, int g, int b) { return p[0] >= r - 3 && p[0] <= r + 3 && p[1] >= g - 3 && p[1] <= g + 3 && p[2] >= b - 3 && p[2] <= b + 3 && p[3] == 255; }
int main(void) {
    static const int c[4][6] = {{16, 128, 128, 0, 0, 0}, {235, 128, 128, 255, 255, 255}, {81, 90, 240, 255, 0, 0}, {41, 240, 110, 0, 0, 255}};
    int bad = 0;
    for (int k = 0; k < 4; k++) {
        uint8_t y[8 * 4], uv[8 * 2], u[4 * 2], v[4 * 2], out[6 * 4 * 4];
        memset(y, c[k][0], sizeof y);
        for (int i = 0; i < 16; i += 2) { uv[i] = (uint8_t)c[k][1]; uv[i + 1] = (uint8_t)c[k][2]; }
        memset(u, c[k][1], sizeof u);
        memset(v, c[k][2], sizeof v);
        yuv_to_rgba(out, 6, 4, y, 8, uv, uv + 1, 8, 2);
        for (int i = 0; i < 24; i++) bad += !near3(out + 4 * i, c[k][3], c[k][4], c[k][5]);
        yuv_to_rgba(out, 6, 4, y, 8, u, v, 4, 1);
        for (int i = 0; i < 24; i++) bad += !near3(out + 4 * i, c[k][3], c[k][4], c[k][5]);
    }
    printf("yuv: %d pixels errados\n", bad);
    return bad != 0;
}
