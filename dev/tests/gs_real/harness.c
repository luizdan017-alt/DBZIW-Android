/* Roda o renderizador REAL do jogo (gs_core.c + gs_gles.c + movie_gl.c) com um quadro montado em pacotes GIF, no OpenGL ES (llvmpipe)
 * ou na vkgl (lavapipe, superficie sem tela, validacao ligada), na MESMA ligacao com os dois backends (como no APK).
 * uso: harness gl|vk <saida.raw> [quadros] [trocar_janela] */
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include "vkhost.h"

#define W 960
#define H 544
void iw_gpu_select_vulkan(void);
void Gs_Gif(const uint8_t *p, uint32_t qwc);
int GsRef_On(void);
void GsRef_FrameEndGs(void);
/* os glReadPixels de cada lado */
void vkgl_glReadPixels(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);

/* ---- plataforma ---- */
void rt_log(const char *f, ...) { va_list a; va_start(a, f); printf("  [rt] "); vprintf(f, a); printf("\n"); fflush(stdout); va_end(a); }
int rt_log_once(const char *k, const char *f, ...) { (void)k; va_list a; va_start(a, f); printf("  [rt1] "); vprintf(f, a); printf("\n"); va_end(a); return 1; }
uint64_t rt_now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000u + t.tv_nsec / 1000; }
typedef struct PlatMutex { pthread_mutex_t m; } PlatMutex;
typedef struct PlatCond { pthread_cond_t c; } PlatCond;
PlatMutex *plat_mutex_create(void) { PlatMutex *m = calloc(1, sizeof *m); pthread_mutex_init(&m->m, NULL); return m; }
void plat_mutex_lock(PlatMutex *m) { pthread_mutex_lock(&m->m); }
void plat_mutex_unlock(PlatMutex *m) { pthread_mutex_unlock(&m->m); }
PlatCond *plat_cond_create(void) { PlatCond *c = calloc(1, sizeof *c); pthread_cond_init(&c->c, NULL); return c; }
void plat_cond_broadcast(PlatCond *c) { pthread_cond_broadcast(&c->c); }
void plat_cond_wait(PlatCond *c, PlatMutex *m) { pthread_cond_wait(&c->c, &m->m); }
void plat_cond_signal(PlatCond *c) { pthread_cond_signal(&c->c); }
int plat_cond_timedwait_us(PlatCond *c, PlatMutex *m, uint32_t us) {
    struct timespec t; clock_gettime(CLOCK_REALTIME, &t); t.tv_nsec += (long)(us % 1000000) * 1000; t.tv_sec += us / 1000000 + t.tv_nsec / 1000000000; t.tv_nsec %= 1000000000;
    return pthread_cond_timedwait(&c->c, &m->m, &t) != 0;
}
void plat_sleep_us(uint32_t us) { usleep(us); }
static void (*s_fn)(void *); static void *s_arg;
static void *tramp(void *p) { (void)p; s_fn(s_arg); return NULL; }
void *plat_thread_create(const char *n, void (*fn)(void *), void *arg, int kb, int core) { (void)n; (void)kb; (void)core; static pthread_t t; s_fn = fn; s_arg = arg; pthread_create(&t, NULL, tramp, NULL); return &t; }
void *plat_file_open(const char *p) { (void)p; return NULL; }
long plat_file_pread(void *f, void *b, size_t n, uint64_t o) { (void)f; (void)b; (void)n; (void)o; return -1; }
void plat_file_close(void *f) { (void)f; }
void plat_log_flush(void) {}
const char *plat_data_dir(void) { return "/tmp/iwt"; }
int ux_res_pct(void) { return 100; }
static uint64_t s_priv[0x2000 / 8];
uint32_t gs_disp_read32(uint32_t a) { uint64_t v = s_priv[(a & 0x1FF8) >> 3]; return (a & 4) ? (uint32_t)(v >> 32) : (uint32_t)v; }

/* ---- captura ---- */
static uint32_t s_shot[W * H], s_screen[W * H];
static volatile int s_presents;
static int s_want_screen;
static unsigned s_win_gen = 1;
static VkcCtx *s_ctx_seen;

/* GL: EGL sem tela */
static EGLDisplay s_dpy; static EGLSurface s_surf;
int plat_gl_init(void) {
    s_dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(s_dpy, NULL, NULL)) return -1;
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint ca[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 16, EGL_NONE};
    EGLConfig c; EGLint n = 0;
    if (!eglChooseConfig(s_dpy, ca, &c, 1, &n) || !n) return -1;
    EGLint pa[] = {EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE}, cta[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    s_surf = eglCreatePbufferSurface(s_dpy, c, pa);
    EGLContext x = eglCreateContext(s_dpy, c, EGL_NO_CONTEXT, cta);
    return eglMakeCurrent(s_dpy, s_surf, s_surf, x) ? 0 : -1;
}
void plat_gl_screen(int *w, int *h) { *w = W; *h = H; }
void *plat_gl_proc(const char *n) { return (void *)eglGetProcAddress(n); }
void plat_gl_present(int w, int h) { (void)w; (void)h; glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, s_shot); __sync_fetch_and_add(&s_presents, 1); }

/* VK: vkhost com superficie sem tela */
static void *h_window(void *u, unsigned *gen, int wait) { (void)u; (void)wait; *gen = __atomic_load_n(&s_win_gen, __ATOMIC_SEQ_CST); return (void *)1; }
static void h_release(void *u, void *w) { (void)u; (void)w; }
static int h_surface(VkcCtx *c, void *w) { (void)w; s_ctx_seen = c; return vkc_surface_headless(c); }
static void h_before(void *u) {
    (void)u;
    vkgl_glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, s_shot);
    if (s_want_screen) vkgl_debug_screen(s_screen, W, H);
    __sync_fetch_and_add(&s_presents, 1);
}
static int s_presented_ok, s_failed;
static void h_presented(void *u) { (void)u; s_presented_ok++; }
static void h_failed(void *u, const char *why) { (void)u; printf("FALHA DO VULKAN: %s\n", why); s_failed = 1; }
static void vklog(void *u, const char *l) { (void)u; if (!strstr(l, "  ") || strstr(l, "VUID") || strstr(l, "rro")) printf("  [vk] %s\n", l); else printf("  [vk] %s\n", l); }

/* ---- pacotes GIF ---- */
static uint64_t pk[1 << 17][2]; static int np;
static void tag(unsigned nloop, int flg, int nreg, uint64_t regs) { pk[np][0] = nloop | 1ull << 15 | (uint64_t)flg << 58 | (uint64_t)nreg << 60; pk[np][1] = regs; np++; }
static int ad_at, ad_n;
static void ad_begin(void) { ad_at = np; np++; ad_n = 0; }
static void ad(int reg, uint64_t v) { pk[np][0] = v; pk[np][1] = (uint64_t)reg; np++; ad_n++; }
static void ad_end(void) { int save = np; np = ad_at; tag((unsigned)ad_n, 0, 1, 0xE); np = save; }
static void send(void) { Gs_Gif((const uint8_t *)pk, (uint32_t)np); np = 0; }
static uint64_t xyz(int x, int y, uint32_t z) { return (uint64_t)(uint16_t)((x + 2048 - 256) * 16) | (uint64_t)(uint16_t)((y + 2048 - 224) * 16) << 16 | (uint64_t)z << 32; }
static uint64_t rgba(int r, int g, int b, int a) { return (uint64_t)r | (uint64_t)g << 8 | (uint64_t)b << 16 | (uint64_t)a << 24 | (uint64_t)0x3f800000u << 32; }
static uint64_t uv(int u, int v) { return (uint64_t)(u * 16 + 8) | (uint64_t)(v * 16 + 8) << 16; }

static void upload(uint32_t bp, uint32_t bw, uint32_t psm, int w, int h, const void *px, size_t bytes) {
    ad_begin();
    ad(0x50, (uint64_t)bp << 32 | (uint64_t)bw << 48 | (uint64_t)psm << 56);
    ad(0x51, 0);
    ad(0x52, (uint64_t)w | (uint64_t)h << 32);
    ad(0x53, 0);
    ad_end();
    size_t q = (bytes + 15) / 16;
    tag((unsigned)q, 2, 0, 0);
    memset(pk[np], 0, q * 16);
    memcpy(pk[np], px, bytes);
    np += (int)q;
    send();
}

static void sprite(int x0, int y0, int x1, int y1, uint32_t z, uint64_t col, int prim_flags, int u0, int v0, int u1, int v1) {
    ad(0x00, 6 | prim_flags);
    ad(0x01, col);
    ad(0x03, uv(u0, v0)); ad(0x05, xyz(x0, y0, z));
    ad(0x03, uv(u1, v1)); ad(0x05, xyz(x1, y1, z));
}

#define ABE (1 << 6)
#define TME (1 << 4)
#define FST (1 << 8)
#define IIP (1 << 3)

static void frame(int n) {
    static uint32_t tex[64 * 64], clut[256];
    static uint8_t idx[64 * 64];
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            tex[y * 64 + x] = ((x / 8 + y / 8) & 1) ? 0x80ffffffu : 0x80000000u | (uint32_t)(x * 4) | (uint32_t)(y * 4) << 8;
            idx[y * 64 + x] = (uint8_t)(x * 2 + y * 2 + n);
        }
    for (int i = 0; i < 256; i++) clut[i] = 0x80000000u | (uint32_t)i | (uint32_t)(255 - i) << 8 | (uint32_t)((i * 3) & 255) << 16;
    upload(0x2000, 1, 0, 64, 64, tex, sizeof tex);
    upload(0x2200, 1, 0x13, 64, 64, idx, sizeof idx);   /* PSMT8 */
    upload(0x2400, 1, 0, 16, 16, clut, sizeof clut);

    ad_begin();
    ad(0x1A, 1);                                              /* PRMODECONT */
    ad(0x4C, 0 | (uint64_t)8 << 16);                          /* FRAME: fbp 0, 512 */
    ad(0x4E, 0x100 | (uint64_t)1 << 24);                      /* ZBUF Z24 */
    ad(0x18, (uint64_t)((2048 - 256) * 16) | (uint64_t)((2048 - 224) * 16) << 32);
    ad(0x40, (uint64_t)511 << 16 | (uint64_t)447 << 48);
    ad(0x46, 1);
    ad(0x47, 1 << 16 | 1 << 17);                              /* ZTST sempre */
    sprite(0, 0, 512, 448, 1, rgba(20, 40, 80, 0x80), 0, 0, 0, 0, 0);
    ad(0x47, 1 << 16 | 2 << 17);                              /* ZTST >= */
    /* triangulos com gradiente e profundidade */
    ad(0x00, 3 | IIP);
    ad(0x01, rgba(255, 0, 0, 0x80)); ad(0x05, xyz(20, 20, 500));
    ad(0x01, rgba(0, 255, 0, 0x80)); ad(0x05, xyz(240, 40, 500));
    ad(0x01, rgba(0, 0, 255, 0x80)); ad(0x05, xyz(60, 220, 500));
    ad(0x01, rgba(255, 255, 0, 0x80)); ad(0x05, xyz(10, 100, 200));   /* atras: parcialmente escondido */
    ad(0x01, rgba(255, 255, 0, 0x80)); ad(0x05, xyz(260, 100, 200));
    ad(0x01, rgba(255, 255, 0, 0x80)); ad(0x05, xyz(130, 260, 900));
    /* textura CT32, modulate */
    ad(0x06, 0x2000 | (uint64_t)1 << 14 | (uint64_t)6 << 26 | (uint64_t)6 << 30 | (uint64_t)1 << 34);
    ad(0x14, 0);
    ad(0x08, 5);
    sprite(270, 20, 398, 148, 1000, rgba(128, 128, 128, 0x80), TME | FST, 0, 0, 64, 64);
    /* textura paletada PSMT8 + CLUT */
    ad(0x06, 0x2200 | (uint64_t)1 << 14 | (uint64_t)0x13 << 20 | (uint64_t)6 << 26 | (uint64_t)6 << 30 | (uint64_t)1 << 34 | (uint64_t)0x2400 << 37 | (uint64_t)1 << 61);
    sprite(404, 20, 500, 148, 1000, rgba(128, 128, 128, 0x80), TME | FST, 0, 0, 64, 64);
    /* mistura: (Cs - Cd) * As + Cd, e aditiva */
    ad(0x42, 0x44);
    sprite(100, 120, 360, 300, 1100, rgba(255, 128, 0, 0x40), ABE, 0, 0, 0, 0);
    ad(0x42, 0x48);
    sprite(200, 180, 440, 340, 1100, rgba(0, 90, 160, 0x80), ABE, 0, 0, 0, 0);
    /* linhas e pontos */
    for (int i = 0; i < 8; i++) {
        ad(0x00, 1); ad(0x01, rgba(255, 255, 255, 0x80)); ad(0x05, xyz(20 + i * 30, 330, 2000)); ad(0x05, xyz(20 + i * 30, 430, 2000));
        ad(0x00, 0); ad(0x01, rgba(255, 0, 255, 0x80)); ad(0x05, xyz(20 + i * 30, 440, 2000));
    }
    /* renderizar em textura (fbp 0x140, 256x256) e usar o resultado */
    ad(0x4C, 0x140 | (uint64_t)4 << 16);
    ad(0x40, (uint64_t)255 << 16 | (uint64_t)255 << 48);
    ad(0x47, 1 << 16 | 1 << 17);
    sprite(0, 0, 256, 256, 1, rgba(0, 128, 64, 0x80), 0, 0, 0, 0, 0);
    sprite(32, 32, 224, 128, 1, rgba(220, 220, 40 + (n & 7) * 20, 0x80), 0, 0, 0, 0, 0);
    ad(0x4C, 0 | (uint64_t)8 << 16);
    ad(0x40, (uint64_t)511 << 16 | (uint64_t)447 << 48);
    ad(0x06, (0x140 << 5) | (uint64_t)4 << 14 | (uint64_t)8 << 26 | (uint64_t)8 << 30 | (uint64_t)1 << 34);
    sprite(380, 260, 508, 388, 3000, rgba(128, 128, 128, 0x80), TME | FST, 0, 0, 256, 256);
    ad_end();
    send();
    GsRef_FrameEndGs();
}

int main(int argc, char **argv) {
    int vk = argc > 1 && !strcmp(argv[1], "vk");
    const char *out = argc > 2 ? argv[2] : "/tmp/iwt/shot.raw";
    int frames = argc > 3 ? atoi(argv[3]) : 6, swap_every = argc > 4 ? atoi(argv[4]) : 0;
    setenv("BT3_GS", "gpu", 1);
    setenv("IW_SHADER_CACHE", "0", 1);
    if (vk) {
        static const VkHostOps ops = {h_window, h_release, h_surface, h_before, h_presented, h_failed, NULL};
        char why[256] = "";
        vkgl_set_cache("/tmp/iwt/pipelines.bin");
        if (vkhost_start(&ops, "libvulkan.so.1", W, H, 1, vklog, NULL, why, sizeof why) != 0) { printf("vkhost_start: %s\n", why); return 1; }
        iw_gpu_select_vulkan();
    }
    s_priv[0] = 1;                                                       /* PMODE: circuito 1 */
    s_priv[0x70 >> 3] = 0 | (uint64_t)8 << 9;                            /* DISPFB1 */
    s_priv[0x80 >> 3] = (uint64_t)4 << 23 | (uint64_t)(2560 - 1) << 32 | (uint64_t)447 << 44;   /* DISPLAY1 */
    if (!GsRef_On()) return 1;
    for (int i = 0; i < frames; i++) {
        if (swap_every && i && i % swap_every == 0) __atomic_add_fetch(&s_win_gen, 1, __ATOMIC_SEQ_CST);   /* o Android trocou a Surface */
        if (i == frames - 1) s_want_screen = 1;
        int before = s_presents;
        frame(i);
        for (int t = 0; t < 2000 && s_presents == before; t++) usleep(5000);
        if (s_presents == before) { printf("quadro %d nao foi apresentado\n", i); return 1; }
        usleep(30000);
    }
    FILE *f = fopen(out, "wb");
    fwrite(s_shot, 4, W * H, f);
    fclose(f);
    printf("apresentacoes: %d\n", s_presents);
    if (vk) {
        unsigned pipes, subs, passes;
        usleep(200000);   /* a thread de desenho parada */
        vkgl_save_cache();
        vkgl_stats(&pipes, &subs, &passes);
        /* o que vai para a tela (BGRA, de cabeca para baixo) tem de ser o framebuffer 0 */
        long bad = 0;
        const uint8_t *a = (const uint8_t *)s_shot, *b = (const uint8_t *)s_screen;
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                const uint8_t *p = a + 4 * (y * W + x), *q = b + 4 * ((H - 1 - y) * W + x);
                if (p[0] != q[2] || p[1] != q[1] || p[2] != q[0]) bad++;
            }
        printf("vk: quadros na tela %d | falhou %d | pipelines %u submissoes %u passes %u | alocacoes de imagem (pico) %u | mensagens da validacao %u | pixels da tela diferentes %ld\n",
               s_presented_ok, s_failed || vkgl_failed(), pipes, subs, passes, vkgl_alloc_peak(), s_ctx_seen->validation_msgs, bad);
        if (s_failed || vkgl_failed() || s_ctx_seen->validation_msgs || bad || s_presented_ok < frames) return 1;
    }
    fflush(stdout);
    _exit(0);
}
