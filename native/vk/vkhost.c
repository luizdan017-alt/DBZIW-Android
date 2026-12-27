/* vkhost.c - ver vkhost.h. Tudo aqui roda na thread que desenha (depois de vkhost_start, que roda antes dela existir). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "vkhost.h"

static VkHostOps g_ops;
static VkcCtx *g_c;
static unsigned g_gen;       /* a troca de janela a que a superficie atual pertence */
static int g_have_swap, g_told;
static char g_last[256];

VkcCtx *vkhost_ctx(void) { return g_c; }

/* guarda a ultima linha do vkcore, para o motivo de uma falha */
static VkcLog g_user_log;
static void *g_user_log_arg;
static void log_tee(void *u, const char *line) {
    (void)u;
    snprintf(g_last, sizeof g_last, "%s", line);
    if (g_user_log) g_user_log(g_user_log_arg, line);
}

static void drop_surface(void) {
    vkgl_swap_destroy();
    g_have_swap = 0;
    if (g_c->surface) {
        g_c->f.vkDestroySurfaceKHR(g_c->inst, g_c->surface, NULL);
        g_c->surface = VK_NULL_HANDLE;
    }
}

static int make_surface(void *win) {
    if (g_ops.surface(g_c, win) != 0) {
        vkc_logf(g_c, "nao consegui criar a superficie Vulkan");
        return -1;
    }
    VkBool32 ok = VK_FALSE;
    g_c->f.vkGetPhysicalDeviceSurfaceSupportKHR(g_c->pd, g_c->qfam, g_c->surface, &ok);
    if (!ok) {
        vkc_logf(g_c, "a fila grafica nao apresenta nesta superficie");
        return -1;
    }
    return 0;
}

int vkhost_start(const VkHostOps *ops, const char *libname, int w, int h, int validate, VkcLog log, void *log_user, char *why, size_t why_cap) {
    g_ops = *ops;
    g_user_log = log;
    g_user_log_arg = log_user;
    g_last[0] = 0;
    int gl_ready = 0;
    void *win = NULL;
    g_c = vkc_create(libname, validate, 1, log_tee, NULL);
    if (!g_c) goto fail;
    win = g_ops.window(g_ops.user, &g_gen, 1);
    if (!win || g_ops.surface(g_c, win) != 0) goto fail;
    if (vkc_pick_device(g_c, 1) != 0 || vkc_make_device(g_c, 1) != 0 || !g_c->has_swapchain_ext) goto fail;
    if (vkgl_init_headless(g_c, w, h) != 0) goto fail;
    gl_ready = 1;
    if (vkgl_swap_create() != 0) goto fail;
    g_have_swap = 1;
    g_ops.release(g_ops.user, win);
    return 0;
fail:
    if (why && why_cap) snprintf(why, why_cap, "%s", vkgl_failed() ? vkgl_last_error() : g_last[0] ? g_last : "o Vulkan nao iniciou");
    if (win) g_ops.release(g_ops.user, win);
    if (g_c) {
        if (gl_ready) {
            drop_surface();   /* os objetos da vkgl ficam (nunca mais usados); a janela fica livre para o EGL */
        } else {
            vkc_destroy(g_c);
        }
        g_c = NULL;
    }
    return -1;
}

static void tell_failure(const char *why) {
    if (g_told) return;
    g_told = 1;
    if (g_ops.failed) g_ops.failed(g_ops.user, why);
}

int vkgl_plat_gl_init(void) { return g_c ? 0 : -1; }

void vkgl_plat_gl_present(int w, int h) {
    (void)w; (void)h;
    if (!g_c) return;
    if (g_ops.before_present) g_ops.before_present(g_ops.user);
    for (int attempt = 0; attempt < 3; attempt++) {
        if (vkgl_failed()) {
            tell_failure(vkgl_last_error());
            usleep(16000);   /* sem imagem: nao deixar o jogo correr solto */
            return;
        }
        unsigned gen;
        void *win = g_ops.window(g_ops.user, &gen, 0);
        if (!win) {   /* app em segundo plano: solta a superficie e espera, como no EGL */
            drop_surface();
            win = g_ops.window(g_ops.user, &gen, 1);
            if (!win) return;
        }
        if (gen != g_gen || !g_c->surface) {
            drop_surface();
            int bad = make_surface(win);
            g_ops.release(g_ops.user, win);
            if (bad) { usleep(100000); continue; }
            g_gen = gen;
        } else {
            g_ops.release(g_ops.user, win);
        }
        if (!g_have_swap) {
            if (vkgl_swap_create() != 0) { usleep(100000); continue; }
            g_have_swap = 1;
        }
        int r = vkgl_swap_present();
        if (r == VKGL_PRESENT_OK) {
            if (g_ops.presented) g_ops.presented(g_ops.user);
            return;
        }
        if (r == VKGL_PRESENT_STALE) g_have_swap = 0;
        else if (r == VKGL_PRESENT_LOST) drop_surface();
        else { tell_failure(vkgl_last_error()); return; }
    }
}
