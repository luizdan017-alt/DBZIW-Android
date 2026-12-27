/* vkselftest.c - autoteste do Vulkan (etapa 1 do renderizador Vulkan).
 * Verifica no aparelho, com conferencia de pixels, cada recurso que o backend do GS vai usar: mistura (inclusive de
 * fonte dupla), mascara de cor, profundidade, tesoura, renderizar em textura e amostrar, textura com paleta (CLUT),
 * copia para amostrar o que se desenha, e mede leitura de volta e preenchimento. Nao toca no jogo nem no OpenGL. */
#define _GNU_SOURCE
#include "vkselftest.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "vk_shaders.h"
#include "vkcore.h"

#define TW 64
#define TH 64

typedef struct {
    VkcPipeline *pipe;
    VkDescriptorSet ds;
    uint32_t first, count;
    float depth;
    int sx, sy, sw, sh;   /* sw == 0: sem tesoura */
} Draw;

typedef struct {
    VkcCtx *c;
    VkcBuffer vb;
    int pass, fail, skip;
    VkcLog log;
    void *user;
} T;

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void tlog(T *t, const char *fmt, ...) {
    char b[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    if (t->log)
        t->log(t->user, b);
}

static void result(T *t, const char *name, int ok, const char *detail) {
    if (ok)
        t->pass++;
    else
        t->fail++;
    tlog(t, "[%s] %s%s%s", ok ? "OK" : "FALHA", name, detail && detail[0] ? ": " : "", detail ? detail : "");
}

static int near(int a, int b, int tol) {
    return abs(a - b) <= tol;
}

static int px_is(const uint8_t *buf, int w, int x, int y, int r, int g, int b, int a, int tol) {
    const uint8_t *p = buf + ((size_t)y * w + x) * 4;
    return near(p[0], r, tol) && near(p[1], g, tol) && near(p[2], b, tol) && near(p[3], a, tol);
}

static void px_text(const uint8_t *buf, int w, int x, int y, char *out, size_t n) {
    const uint8_t *p = buf + ((size_t)y * w + x) * 4;
    snprintf(out, n, "pixel(%d,%d) = %d,%d,%d,%d", x, y, p[0], p[1], p[2], p[3]);
}

static VkcVertex *quad(VkcVertex *v, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
                       float r, float g, float b, float a) {
    float P[6][4] = {{x0, y0, u0, v0}, {x1, y0, u1, v0}, {x0, y1, u0, v1}, {x1, y0, u1, v0}, {x1, y1, u1, v1}, {x0, y1, u0, v1}};
    for (int i = 0; i < 6; i++) {
        v[i].x = P[i][0];
        v[i].y = P[i][1];
        v[i].u = P[i][2];
        v[i].v = P[i][3];
        v[i].r = r;
        v[i].g = g;
        v[i].b = b;
        v[i].a = a;
    }
    return v + 6;
}

static VkcPipelineDesc desc(const uint32_t *fs, size_t fss, uint32_t ns) {
    VkcPipelineDesc d;
    memset(&d, 0, sizeof d);
    d.vs = spv_quad_vert;
    d.vs_size = sizeof spv_quad_vert;
    d.fs = fs;
    d.fs_size = fss;
    d.color_mask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    d.depth_op = VK_COMPARE_OP_LESS;
    d.n_samplers = ns;
    d.push_size = 4;
    d.src_c = d.src_a = VK_BLEND_FACTOR_ONE;
    d.dst_c = d.dst_a = VK_BLEND_FACTOR_ZERO;
    d.op_c = d.op_a = VK_BLEND_OP_ADD;
    return d;
}

static int render(T *t, VkcImage *color, VkcImage *depth, VkRenderPass rp, int clear, const float clr[4], const Draw *dr, int nd) {
    VkcCtx *c = t->c;
    VkFramebuffer fb = vkc_framebuffer(c, rp, color->view, depth ? depth->view : VK_NULL_HANDLE, color->w, color->h);
    VkCommandBuffer cb = vkc_cmd_begin(c);
    if (!fb || !cb)
        return -1;
    if (!clear)
        vkc_transition(c, cb, color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkClearValue cv[2];
    memset(cv, 0, sizeof cv);
    if (clr)
        memcpy(cv[0].color.float32, clr, 16);
    cv[1].depthStencil.depth = 1.0f;
    VkRenderPassBeginInfo bi;
    memset(&bi, 0, sizeof bi);
    bi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    bi.renderPass = rp;
    bi.framebuffer = fb;
    bi.renderArea.extent.width = color->w;
    bi.renderArea.extent.height = color->h;
    bi.clearValueCount = 2;
    bi.pClearValues = cv;
    c->f.vkCmdBeginRenderPass(cb, &bi, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport vp = {0, 0, (float)color->w, (float)color->h, 0.0f, 1.0f};
    c->f.vkCmdSetViewport(cb, 0, 1, &vp);
    VkDeviceSize off = 0;
    c->f.vkCmdBindVertexBuffers(cb, 0, 1, &t->vb.buf, &off);
    for (int i = 0; i < nd; i++) {
        const Draw *d = &dr[i];
        VkRect2D sc = {{0, 0}, {color->w, color->h}};
        if (d->sw > 0) {
            sc.offset.x = d->sx;
            sc.offset.y = d->sy;
            sc.extent.width = (uint32_t)d->sw;
            sc.extent.height = (uint32_t)d->sh;
        }
        c->f.vkCmdSetScissor(cb, 0, 1, &sc);
        c->f.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, d->pipe->pipe);
        if (d->ds)
            c->f.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, d->pipe->layout, 0, 1, &d->ds, 0, NULL);
        c->f.vkCmdPushConstants(cb, d->pipe->layout, VK_SHADER_STAGE_VERTEX_BIT, 0, 4, &d->depth);
        c->f.vkCmdDraw(cb, d->count, 1, d->first, 0);
    }
    c->f.vkCmdEndRenderPass(cb);
    int rc = vkc_cmd_end_submit(c, cb);
    c->f.vkDestroyFramebuffer(c->dev, fb, NULL);
    color->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    return rc;
}

static int read_target(T *t, VkcImage *im, uint8_t *buf) {
    return vkc_readback(t->c, im, buf, (size_t)im->w * im->h * 4);
}

/* ------------------------------------------------------------------ os testes */
static void run_tests(T *t, int validate) {
    VkcCtx *c = t->c;
    const VkFormat CF = VK_FORMAT_R8G8B8A8_UNORM;
    const VkImageUsageFlags UT = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                 VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    char buf[200];
    uint8_t *img = (uint8_t *)malloc((size_t)TW * TH * 4);
    VkcImage tgt, tgt2, tex, pal, depth;
    memset(&depth, 0, sizeof depth);
    VkRenderPass rp_clear = vkc_renderpass(c, CF, VK_FORMAT_UNDEFINED, 1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    VkRenderPass rp_load = vkc_renderpass(c, CF, VK_FORMAT_UNDEFINED, 0, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    VkDescriptorPool dpool = vkc_desc_pool(c, 64, 64);
    VkSampler nearest = vkc_sampler(c, VK_FILTER_NEAREST);
    int ok = vkc_image_create(c, &tgt, TW, TH, CF, UT, 0) == 0 && vkc_image_create(c, &tgt2, TW, TH, CF, UT, 0) == 0 &&
             vkc_image_create(c, &tex, 4, 4, CF, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 0) == 0 &&
             vkc_image_create(c, &pal, 256, 1, CF, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 0) == 0;
    result(t, "criar imagens, buffers e passes", ok && rp_clear && rp_load && dpool, "");
    if (!ok || !rp_clear || !rp_load || !dpool) {
        free(img);
        return;
    }

    /* pipelines */
    VkcPipeline p_flat, p_flat_mask, p_tex, p_alpha, p_add, p_clut, p_dual, p_d_w, p_d_nw;
    VkcPipelineDesc d = desc(spv_flat_frag, sizeof spv_flat_frag, 0);
    int pk = vkc_pipeline_create(c, &p_flat, &d, rp_clear) == 0;
    VkcPipelineDesc dm = d;
    dm.color_mask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
    pk &= vkc_pipeline_create(c, &p_flat_mask, &dm, rp_load) == 0;
    VkcPipelineDesc dt = desc(spv_tex_frag, sizeof spv_tex_frag, 1);
    pk &= vkc_pipeline_create(c, &p_tex, &dt, rp_clear) == 0;
    VkcPipeline p_tex_load;
    pk &= vkc_pipeline_create(c, &p_tex_load, &dt, rp_load) == 0;
    VkcPipelineDesc da = d;
    da.blend = 1;
    da.src_c = da.src_a = VK_BLEND_FACTOR_SRC_ALPHA;
    da.dst_c = da.dst_a = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    pk &= vkc_pipeline_create(c, &p_alpha, &da, rp_load) == 0;
    VkcPipelineDesc dd = d;
    dd.blend = 1;
    dd.src_c = dd.src_a = VK_BLEND_FACTOR_ONE;
    dd.dst_c = dd.dst_a = VK_BLEND_FACTOR_ONE;
    pk &= vkc_pipeline_create(c, &p_add, &dd, rp_load) == 0;
    VkcPipelineDesc dc = desc(spv_clut_frag, sizeof spv_clut_frag, 2);
    pk &= vkc_pipeline_create(c, &p_clut, &dc, rp_clear) == 0;
    int have_dual = c->feats.dualSrcBlend != 0;
    if (have_dual) {
        VkcPipelineDesc dx = desc(spv_dual_frag, sizeof spv_dual_frag, 0);
        dx.blend = 1;
        dx.src_c = dx.src_a = VK_BLEND_FACTOR_ONE;
        dx.dst_c = VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR;
        dx.dst_a = VK_BLEND_FACTOR_ZERO;
        pk &= vkc_pipeline_create(c, &p_dual, &dx, rp_load) == 0;
    }
    result(t, "criar pipelines (cor, textura, mistura, CLUT, fonte dupla)", pk, "");
    if (!pk) {
        free(img);
        return;
    }
    VkcVertex *V = (VkcVertex *)t->vb.map;
    uint32_t n;
    float clr_blue[4] = {0, 0, 1, 1};

    /* 2. limpar cor */
    {
        float cc[4] = {0.25f, 0.5f, 0.75f, 1.0f};
        render(t, &tgt, NULL, rp_clear, 1, cc, NULL, 0);
        read_target(t, &tgt, img);
        px_text(img, TW, 32, 32, buf, sizeof buf);
        result(t, "limpar a cor do alvo", px_is(img, TW, 32, 32, 64, 128, 191, 255, 2), buf);
    }
    /* 3. quadrado de cor plana */
    {
        VkcVertex *e = quad(V, -1, -1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1);
        n = (uint32_t)(e - V);
        Draw dr = {&p_flat, VK_NULL_HANDLE, 0, n, 0.5f, 0, 0, 0, 0};
        float z[4] = {0, 0, 0, 1};
        render(t, &tgt, NULL, rp_clear, 1, z, &dr, 1);
        read_target(t, &tgt, img);
        px_text(img, TW, 10, 10, buf, sizeof buf);
        result(t, "desenhar um quadrado de cor plana", px_is(img, TW, 10, 10, 255, 0, 0, 255, 1), buf);
    }
    /* 4. textura com vizinho mais proximo: 2x2 */
    {
        uint32_t tx[4] = {0xFF0000FFu, 0xFF00FF00u, 0xFFFF0000u, 0xFFFFFFFFu};   /* ABGR: vermelho, verde, azul, branco */
        VkcImage t2;
        vkc_image_create(c, &t2, 2, 2, CF, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 0);
        vkc_upload_image(c, &t2, tx, sizeof tx);
        VkDescriptorSet ds = vkc_desc_set(c, dpool, p_tex.dsl, &t2.view, &nearest, 1);
        VkcVertex *e = quad(V, -1, -1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1);
        n = (uint32_t)(e - V);
        Draw dr = {&p_tex, ds, 0, n, 0.5f, 0, 0, 0, 0};
        float z[4] = {0, 0, 0, 1};
        render(t, &tgt, NULL, rp_clear, 1, z, &dr, 1);
        read_target(t, &tgt, img);
        int g = px_is(img, TW, 16, 16, 255, 0, 0, 255, 1) && px_is(img, TW, 48, 16, 0, 255, 0, 255, 1) &&
                px_is(img, TW, 16, 48, 0, 0, 255, 255, 1) && px_is(img, TW, 48, 48, 255, 255, 255, 255, 1);
        px_text(img, TW, 48, 16, buf, sizeof buf);
        result(t, "textura 2x2 amostrada com vizinho mais proximo", g, g ? "" : buf);
        vkc_image_destroy(c, &t2);
    }
    /* 5. CLUT: indices R8 + paleta de 256 entradas */
    {
        VkcImage idx;
        vkc_image_create(c, &idx, 4, 1, VK_FORMAT_R8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 0);
        uint8_t ix[4] = {0, 1, 2, 3};
        vkc_upload_image(c, &idx, ix, 4);
        uint32_t pl[256];
        memset(pl, 0, sizeof pl);
        pl[0] = 0xFF0000FFu;   /* vermelho */
        pl[1] = 0xFF00FF00u;   /* verde */
        pl[2] = 0xFFFF0000u;   /* azul */
        pl[3] = 0xFF00FFFFu;   /* amarelo */
        vkc_upload_image(c, &pal, pl, sizeof pl);
        VkImageView vs[2] = {idx.view, pal.view};
        VkSampler ss[2] = {nearest, nearest};
        VkDescriptorSet ds = vkc_desc_set(c, dpool, p_clut.dsl, vs, ss, 2);
        VkcVertex *e = quad(V, -1, -1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1);
        n = (uint32_t)(e - V);
        Draw dr = {&p_clut, ds, 0, n, 0.5f, 0, 0, 0, 0};
        float z[4] = {0, 0, 0, 1};
        render(t, &tgt, NULL, rp_clear, 1, z, &dr, 1);
        read_target(t, &tgt, img);
        int g = px_is(img, TW, 8, 32, 255, 0, 0, 255, 1) && px_is(img, TW, 24, 32, 0, 255, 0, 255, 1) &&
                px_is(img, TW, 40, 32, 0, 0, 255, 255, 1) && px_is(img, TW, 56, 32, 255, 255, 0, 255, 1);
        px_text(img, TW, 24, 32, buf, sizeof buf);
        result(t, "textura de indices + paleta (CLUT do GS)", g, g ? "" : buf);
        vkc_image_destroy(c, &idx);
    }
    /* 6. mistura por alfa */
    {
        render(t, &tgt, NULL, rp_clear, 1, clr_blue, NULL, 0);
        VkcVertex *e = quad(V, -1, -1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 0.5f);
        n = (uint32_t)(e - V);
        Draw dr = {&p_alpha, VK_NULL_HANDLE, 0, n, 0.5f, 0, 0, 0, 0};
        render(t, &tgt, NULL, rp_load, 0, NULL, &dr, 1);
        read_target(t, &tgt, img);
        px_text(img, TW, 32, 32, buf, sizeof buf);
        result(t, "mistura por alfa (SRC_ALPHA / 1-SRC_ALPHA)", px_is(img, TW, 32, 32, 128, 0, 128, 191, 3), buf);
    }
    /* 7. mistura aditiva */
    {
        float cc[4] = {0.5f, 0.25f, 0, 1};
        render(t, &tgt, NULL, rp_clear, 1, cc, NULL, 0);
        VkcVertex *e = quad(V, -1, -1, 1, 1, 0, 0, 1, 1, 0.25f, 0.25f, 0.25f, 0);
        n = (uint32_t)(e - V);
        Draw dr = {&p_add, VK_NULL_HANDLE, 0, n, 0.5f, 0, 0, 0, 0};
        render(t, &tgt, NULL, rp_load, 0, NULL, &dr, 1);
        read_target(t, &tgt, img);
        px_text(img, TW, 32, 32, buf, sizeof buf);
        result(t, "mistura aditiva (ONE / ONE)", px_is(img, TW, 32, 32, 191, 128, 64, 255, 3), buf);
    }
    /* 8. fonte dupla */
    if (have_dual) {
        render(t, &tgt, NULL, rp_clear, 1, clr_blue, NULL, 0);
        VkcVertex *e = quad(V, -1, -1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1);
        n = (uint32_t)(e - V);
        Draw dr = {&p_dual, VK_NULL_HANDLE, 0, n, 0.5f, 0, 0, 0, 0};
        render(t, &tgt, NULL, rp_load, 0, NULL, &dr, 1);
        read_target(t, &tgt, img);
        px_text(img, TW, 32, 32, buf, sizeof buf);
        result(t, "mistura de fonte dupla (ONE / 1-SRC1_COLOR)", px_is(img, TW, 32, 32, 255, 0, 128, 255, 3), buf);
    } else {
        t->skip++;
        tlog(t, "[PULADO] mistura de fonte dupla: o aparelho nao oferece dualSrcBlend");
    }
    /* 9. mascara de cor */
    {
        render(t, &tgt, NULL, rp_clear, 1, clr_blue, NULL, 0);
        VkcVertex *e = quad(V, -1, -1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1);
        n = (uint32_t)(e - V);
        Draw dr = {&p_flat_mask, VK_NULL_HANDLE, 0, n, 0.5f, 0, 0, 0, 0};
        render(t, &tgt, NULL, rp_load, 0, NULL, &dr, 1);
        read_target(t, &tgt, img);
        px_text(img, TW, 32, 32, buf, sizeof buf);
        result(t, "mascara de cor (so R e G)", px_is(img, TW, 32, 32, 255, 0, 255, 255, 1), buf);
    }
    /* 11. tesoura */
    {
        float cc[4] = {0, 0, 0, 1};
        VkcVertex *e = quad(V, -1, -1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1);
        n = (uint32_t)(e - V);
        Draw dr = {&p_flat, VK_NULL_HANDLE, 0, n, 0.5f, 16, 16, 32, 32};
        render(t, &tgt, NULL, rp_clear, 1, cc, &dr, 1);
        read_target(t, &tgt, img);
        px_text(img, TW, 4, 4, buf, sizeof buf);
        result(t, "tesoura (retangulo 16,16 32x32)", px_is(img, TW, 32, 32, 255, 0, 0, 255, 1) && px_is(img, TW, 4, 4, 0, 0, 0, 255, 1) &&
                                                     px_is(img, TW, 60, 60, 0, 0, 0, 255, 1), buf);
    }
    /* 12. renderizar em textura e amostrar */
    {
        float cc[4] = {0, 1, 0, 1};
        render(t, &tgt, NULL, rp_clear, 1, cc, NULL, 0);
        VkDescriptorSet ds = vkc_desc_set(c, dpool, p_tex.dsl, &tgt.view, &nearest, 1);
        VkcVertex *e = quad(V, -1, -1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1);
        n = (uint32_t)(e - V);
        Draw dr = {&p_tex, ds, 0, n, 0.5f, 0, 0, 0, 0};
        float z[4] = {0, 0, 0, 1};
        render(t, &tgt2, NULL, rp_clear, 1, z, &dr, 1);
        read_target(t, &tgt2, img);
        px_text(img, TW, 32, 32, buf, sizeof buf);
        result(t, "renderizar em textura e amostrar o resultado", px_is(img, TW, 32, 32, 0, 255, 0, 255, 1), buf);
    }
    /* 13. copia para amostrar o que se desenha (textura = framebuffer do GS) */
    {
        float green[4] = {0, 1, 0, 1};
        render(t, &tgt, NULL, rp_clear, 1, green, NULL, 0);
        VkCommandBuffer cb = vkc_cmd_begin(c);
        vkc_transition(c, cb, &tgt, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        vkc_transition(c, cb, &tgt2, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkImageCopy cp;
        memset(&cp, 0, sizeof cp);
        cp.srcSubresource.aspectMask = cp.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        cp.srcSubresource.layerCount = cp.dstSubresource.layerCount = 1;
        cp.extent.width = TW;
        cp.extent.height = TH;
        cp.extent.depth = 1;
        c->f.vkCmdCopyImage(cb, tgt.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, tgt2.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
        vkc_transition(c, cb, &tgt2, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        vkc_cmd_end_submit(c, cb);
        VkDescriptorSet ds = vkc_desc_set(c, dpool, p_tex_load.dsl, &tgt2.view, &nearest, 1);
        VkcVertex *e = quad(V, 0, -1, 1, 1, 0.5f, 0, 1, 1, 1, 1, 1, 1);   /* metade direita, amostrando a copia */
        n = (uint32_t)(e - V);
        Draw dr = {&p_tex_load, ds, 0, n, 0.5f, 0, 0, 0, 0};
        float blue[4] = {0, 0, 1, 1};
        render(t, &tgt, NULL, rp_clear, 1, blue, &dr, 1);   /* sobrescreve o alvo original e desenha a copia antiga */
        read_target(t, &tgt, img);
        px_text(img, TW, 48, 32, buf, sizeof buf);
        result(t, "copiar o alvo para amostrar enquanto se redesenha", px_is(img, TW, 48, 32, 0, 255, 0, 255, 1) && px_is(img, TW, 16, 32, 0, 0, 255, 255, 1), buf);
    }
    /* 10. profundidade */
    {
        VkFormat cand[3] = {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D16_UNORM};
        const char *nm[3] = {"D32", "D24S8", "D16"};
        VkFormat df = VK_FORMAT_UNDEFINED;
        char sup[80] = "";
        for (int i = 0; i < 3; i++) {
            VkFormatProperties fp;
            c->f.vkGetPhysicalDeviceFormatProperties(c->pd, cand[i], &fp);
            if (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) {
                strcat(sup, nm[i]);
                strcat(sup, " ");
                if (df == VK_FORMAT_UNDEFINED)
                    df = cand[i];
            }
        }
        tlog(t, "          formatos de profundidade aceitos: %s", sup[0] ? sup : "(nenhum)");
        if (df == VK_FORMAT_UNDEFINED) {
            result(t, "profundidade", 0, "nenhum formato de profundidade");
        } else {
            vkc_image_create(c, &depth, TW, TH, df, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, 0);
            VkRenderPass rpd = vkc_renderpass(c, CF, df, 1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            VkcPipelineDesc w = desc(spv_flat_frag, sizeof spv_flat_frag, 0);
            w.depth_test = 1;
            w.depth_write = 1;
            VkcPipelineDesc nw = w;
            nw.depth_write = 0;
            int ok2 = vkc_pipeline_create(c, &p_d_w, &w, rpd) == 0 && vkc_pipeline_create(c, &p_d_nw, &nw, rpd) == 0;
            VkcVertex *e = quad(V, -1, -1, 1, 1, 0, 0, 1, 1, 0, 1, 0, 1);   /* A: verde */
            uint32_t na = (uint32_t)(e - V);
            e = quad(e, -1, -1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1);                /* B: vermelho */
            e = quad(e, -1, -1, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1);                /* C: azul */
            float z[4] = {0, 0, 0, 1};
            Draw d1[2] = {{&p_d_w, VK_NULL_HANDLE, 0, na, 0.3f, 0, 0, 0, 0}, {&p_d_w, VK_NULL_HANDLE, na, na, 0.6f, 0, 0, 0, 0}};
            render(t, &tgt, &depth, rpd, 1, z, d1, 2);
            read_target(t, &tgt, img);
            px_text(img, TW, 32, 32, buf, sizeof buf);
            result(t, "teste de profundidade LESS (o mais longe fica escondido)", ok2 && px_is(img, TW, 32, 32, 0, 255, 0, 255, 1), buf);
            Draw d2[3] = {{&p_d_w, VK_NULL_HANDLE, 0, na, 0.3f, 0, 0, 0, 0},
                          {&p_d_nw, VK_NULL_HANDLE, na, na, 0.1f, 0, 0, 0, 0},
                          {&p_d_nw, VK_NULL_HANDLE, 2 * na, na, 0.2f, 0, 0, 0, 0}};
            render(t, &tgt, &depth, rpd, 1, z, d2, 3);
            read_target(t, &tgt, img);
            px_text(img, TW, 32, 32, buf, sizeof buf);
            result(t, "escrita de profundidade desligada (o desenho nao empurra o que vem depois)", ok2 && px_is(img, TW, 32, 32, 0, 0, 255, 255, 1), buf);
            vkc_pipeline_destroy(c, &p_d_w);
            vkc_pipeline_destroy(c, &p_d_nw);
            c->f.vkDestroyRenderPass(c->dev, rpd, NULL);
            vkc_image_destroy(c, &depth);
        }
    }
    /* 14. leitura de volta de 960x544 */
    {
        VkcImage big;
        vkc_image_create(c, &big, 960, 544, CF, UT, 0);
        float cc[4] = {0.2f, 0.4f, 0.6f, 1};
        render(t, &big, NULL, rp_clear, 1, cc, NULL, 0);
        size_t sz = 960u * 544u * 4u;
        uint8_t *bb = (uint8_t *)malloc(sz);
        double t0 = now_ms();
        int rc = 0;
        for (int i = 0; i < 5; i++)
            rc |= vkc_readback(c, &big, bb, sz);
        double ms = (now_ms() - t0) / 5.0;
        snprintf(buf, sizeof buf, "%.2f ms por quadro (960x544, 2 MB)", ms);
        result(t, "leitura de volta (medicao)", rc == 0 && px_is(bb, 960, 480, 272, 51, 102, 153, 255, 2), buf);
        free(bb);
        vkc_image_destroy(c, &big);
    }
    /* 15. preenchimento: muitos quadrados cheios com mistura */
    {
        VkcImage big;
        vkc_image_create(c, &big, 960, 544, CF, UT, 0);
        VkcVertex *e = quad(V, -1, -1, 1, 1, 0, 0, 1, 1, 0.02f, 0.02f, 0.02f, 0.05f);
        n = (uint32_t)(e - V);
        enum { NQ = 60 };
        Draw dr[NQ];
        for (int i = 0; i < NQ; i++) {
            Draw q = {&p_alpha, VK_NULL_HANDLE, 0, n, 0.5f, 0, 0, 0, 0};
            dr[i] = q;
        }
        float cc[4] = {0, 0, 0, 1};
        render(t, &big, NULL, rp_clear, 1, cc, dr, 1);
        double t0 = now_ms();
        for (int i = 0; i < 3; i++)
            render(t, &big, NULL, rp_clear, 1, cc, dr, NQ);
        double ms = (now_ms() - t0) / 3.0;
        double mpix = (double)NQ * 960.0 * 544.0 / 1e6;
        snprintf(buf, sizeof buf, "%d quadrados cheios 960x544 com mistura: %.1f ms (%.0f Mpixels/s)", NQ, ms, mpix / (ms / 1000.0));
        result(t, "preenchimento com mistura (medicao)", 1, buf);
        vkc_image_destroy(c, &big);
    }

    vkc_pipeline_destroy(c, &p_flat);
    vkc_pipeline_destroy(c, &p_flat_mask);
    vkc_pipeline_destroy(c, &p_tex);
    vkc_pipeline_destroy(c, &p_tex_load);
    vkc_pipeline_destroy(c, &p_alpha);
    vkc_pipeline_destroy(c, &p_add);
    vkc_pipeline_destroy(c, &p_clut);
    if (have_dual)
        vkc_pipeline_destroy(c, &p_dual);
    c->f.vkDestroyDescriptorPool(c->dev, dpool, NULL);
    c->f.vkDestroyRenderPass(c->dev, rp_clear, NULL);
    c->f.vkDestroyRenderPass(c->dev, rp_load, NULL);
    vkc_image_destroy(c, &tgt);
    vkc_image_destroy(c, &tgt2);
    vkc_image_destroy(c, &tex);
    vkc_image_destroy(c, &pal);
    free(img);
    (void)validate;
}

/* 16. swapchain: apresenta alguns quadros animados */
static void run_present(T *t) {
    VkcCtx *c = t->c;
    VkcSwapchain sc;
    if (vkc_swapchain_create(c, &sc, 960, 544) != 0) {
        result(t, "swapchain", 0, "nao consegui criar");
        return;
    }
    char b[160];
    snprintf(b, sizeof b, "%u imagens, %ux%u, formato %d, modo FIFO", sc.count, sc.ext.width, sc.ext.height, (int)sc.fmt);
    tlog(t, "          %s", b);
    VkSemaphoreCreateInfo si;
    memset(&si, 0, sizeof si);
    si.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkSemaphore acq, done;
    c->f.vkCreateSemaphore(c->dev, &si, NULL, &acq);
    c->f.vkCreateSemaphore(c->dev, &si, NULL, &done);
    VkcImage fake;
    int frames = 0, bad = 0;
    double t0 = now_ms();
    for (int f = 0; f < 30; f++) {
        uint32_t idx = 0;
        VkResult r = c->f.vkAcquireNextImageKHR(c->dev, sc.sc, 2000000000ull, acq, VK_NULL_HANDLE, &idx);
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) {
            bad++;
            break;
        }
        VkCommandBuffer cb = vkc_cmd_begin(c);
        memset(&fake, 0, sizeof fake);
        fake.img = sc.images[idx];
        fake.aspect = VK_IMAGE_ASPECT_COLOR_BIT;
        fake.layout = VK_IMAGE_LAYOUT_UNDEFINED;
        vkc_transition(c, cb, &fake, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkClearColorValue cc;
        float k = (f % 30) / 30.0f;
        cc.float32[0] = k;
        cc.float32[1] = 0.2f;
        cc.float32[2] = 1.0f - k;
        cc.float32[3] = 1.0f;
        VkImageSubresourceRange rg = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        c->f.vkCmdClearColorImage(cb, fake.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cc, 1, &rg);
        vkc_transition(c, cb, &fake, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
        c->f.vkEndCommandBuffer(cb);
        VkPipelineStageFlags ws = VK_PIPELINE_STAGE_TRANSFER_BIT;
        VkSubmitInfo sub;
        memset(&sub, 0, sizeof sub);
        sub.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        sub.waitSemaphoreCount = 1;
        sub.pWaitSemaphores = &acq;
        sub.pWaitDstStageMask = &ws;
        sub.commandBufferCount = 1;
        sub.pCommandBuffers = &cb;
        sub.signalSemaphoreCount = 1;
        sub.pSignalSemaphores = &done;
        c->f.vkQueueSubmit(c->queue, 1, &sub, VK_NULL_HANDLE);
        VkPresentInfoKHR pi;
        memset(&pi, 0, sizeof pi);
        pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores = &done;
        pi.swapchainCount = 1;
        pi.pSwapchains = &sc.sc;
        pi.pImageIndices = &idx;
        r = c->f.vkQueuePresentKHR(c->queue, &pi);
        c->f.vkQueueWaitIdle(c->queue);
        c->f.vkFreeCommandBuffers(c->dev, c->pool, 1, &cb);
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) {
            bad++;
            break;
        }
        frames++;
    }
    double ms = now_ms() - t0;
    snprintf(b, sizeof b, "%d quadros apresentados em %.0f ms (%.1f ms por quadro)", frames, ms, frames ? ms / frames : 0.0);
    result(t, "swapchain: acordar, desenhar e apresentar", frames == 30 && bad == 0, b);
    c->f.vkDeviceWaitIdle(c->dev);
    c->f.vkDestroySemaphore(c->dev, acq, NULL);
    c->f.vkDestroySemaphore(c->dev, done, NULL);
    vkc_swapchain_destroy(c, &sc);
}

int vkc_selftest(const VkcSelftestOpts *o, VkcLog log, void *user) {
    T t;
    memset(&t, 0, sizeof t);
    t.log = log;
    t.user = user;
    tlog(&t, "=== Autoteste do Vulkan ===");
    VkcCtx *c = vkc_create(o->libname, o->validate, o->surface_kind != VKC_SURFACE_NONE, log, user);
    if (!c) {
        result(&t, "carregar o Vulkan", 0, "falhou");
        return 1;
    }
    t.c = c;
    int surf_ok = 0;
    if (o->surface_kind == VKC_SURFACE_HEADLESS)
        surf_ok = vkc_surface_headless(c) == 0;
#ifdef VKC_ANDROID
    else if (o->surface_kind == VKC_SURFACE_ANDROID && o->window)
        surf_ok = vkc_surface_android(c, o->window) == 0;
#endif
    if (o->surface_kind != VKC_SURFACE_NONE && !surf_ok)
        tlog(&t, "[AVISO] nao consegui criar a superficie: o teste de apresentacao sera pulado");
    if (vkc_pick_device(c, surf_ok) != 0 || vkc_make_device(c, surf_ok) != 0) {
        result(&t, "criar o dispositivo", 0, "falhou");
        vkc_destroy(c);
        return 1;
    }
    char b[200];
    uint32_t v = c->props.apiVersion;
    snprintf(b, sizeof b, "%s | Vulkan %u.%u.%u | driver 0x%08x | validacao %s", c->props.deviceName, v >> 22, (v >> 12) & 0x3FF, v & 0xFFF,
             c->props.driverVersion, c->validation_on ? "LIGADA" : "desligada");
    result(&t, "dispositivo e fila grafica", 1, b);
    tlog(&t, "          libvulkan: %s | fornecedor 0x%04x, dispositivo 0x%04x", c->custom_driver ? "DRIVER PERSONALIZADO (aberto pela libadrenotools)" : "do sistema",
         c->props.vendorID, c->props.deviceID);
    tlog(&t, "          dualSrcBlend: %s | independentBlend: %s | maxImageDimension2D: %u | maxPushConstants: %u",
         c->feats.dualSrcBlend ? "sim" : "NAO", c->feats.independentBlend ? "sim" : "NAO", c->props.limits.maxImageDimension2D,
         c->props.limits.maxPushConstantsSize);
    if (vkc_buffer_create(c, &t.vb, 64 * 1024, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 1) != 0) {
        result(&t, "buffer de vertices", 0, "falhou");
    } else {
        run_tests(&t, o->validate);
        if (surf_ok)
            run_present(&t);
        else if (o->surface_kind != VKC_SURFACE_NONE) {
            t.skip++;
            tlog(&t, "[PULADO] swapchain");
        }
        vkc_buffer_destroy(c, &t.vb);
    }
    if (c->validation_on) {
        snprintf(b, sizeof b, "%u mensagem(ns) das camadas de validacao", c->validation_msgs);
        result(&t, "validacao do uso da API", c->validation_msgs == 0, b);
    }
    tlog(&t, "=== %d passaram, %d falharam, %d puladas ===", t.pass, t.fail, t.skip);
    int fails = t.fail;
    vkc_destroy(c);
    return fails;
}
