/* (Android build) A pixel rectangle of a GS transfer written into a target that is drawn at another scale: the pixels at the
   target's scale, each repeated (nearest). Same arithmetic as the loop it replaces (the source coordinate of each destination
   pixel: (int)((float)(dst + origin) / scale) - the rectangle's own origin, kept inside it); but the columns are worked out
   once, a row that reads the same source row as the one before is copied from it, and the buffer is kept between calls. */
static uint32_t *iw_cs_buf;
static size_t iw_cs_cap;
static int *iw_cs_col;
static int iw_cs_colcap;
static uint32_t *iw_copy_scaled(const uint32_t *src, int w, int h, int ox, int oy, int x0, int y0, int sw, int sh, float rsx, float rsy) {
    if (sw <= 0 || sh <= 0 || w <= 0 || h <= 0)
        return NULL;
    size_t need = (size_t)sw * (size_t)sh;
    if (need > iw_cs_cap) {
        uint32_t *nb = realloc(iw_cs_buf, need * 4);
        if (!nb)
            return NULL;
        iw_cs_buf = nb;
        iw_cs_cap = need;
    }
    if (sw > iw_cs_colcap) {
        int *nc = realloc(iw_cs_col, (size_t)sw * sizeof(int));
        if (!nc)
            return NULL;
        iw_cs_col = nc;
        iw_cs_colcap = sw;
    }
    for (int xx = 0; xx < sw; xx++) {
        int sx = (int)((float)(xx + x0) / rsx) - ox;
        iw_cs_col[xx] = sx < 0 ? 0 : sx >= w ? w - 1 : sx;
    }
    int prev_sy = -1;
    for (int yy = 0; yy < sh; yy++) {
        int sy = (int)((float)(yy + y0) / rsy) - oy;
        sy = sy < 0 ? 0 : sy >= h ? h - 1 : sy;
        uint32_t *dst = iw_cs_buf + (size_t)yy * sw;
        if (yy > 0 && sy == prev_sy) {
            memcpy(dst, dst - sw, (size_t)sw * 4);
        } else {
            const uint32_t *row = src + (size_t)sy * w;
            for (int xx = 0; xx < sw; xx++)
                dst[xx] = row[iw_cs_col[xx]];
        }
        prev_sy = sy;
    }
    return iw_cs_buf;
}
