/* Teste diferencial da camada GL-sobre-Vulkan (native/vk/vkgl.c): as mesmas cenas de chamadas OpenGL ES rodam no GL de verdade (llvmpipe, EGL sem
 * tela) e na vkgl (lavapipe, validacao ligada); os pixels finais sao comparados. Uso: gl_diff <pasta dos .glsl do gs_gles.c> [semente] [repeticoes] */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../native/vk/vkgl.h"
#define SW 64
#define SH 64
void scene_gl(int, uint32_t, uint8_t *, uint8_t *);
void scene_vk(int, uint32_t, uint8_t *, uint8_t *);
void set_texts_gl(const char *, const char *, const char *, const char *, const char *, const char *);
void set_texts_vk(const char *, const char *, const char *, const char *, const char *, const char *);
void gl_scene_init_hidden(void);

static char *slurp(const char *dir, const char *name) {
    char p[512]; snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "rb"); if (!f) { fprintf(stderr, "nao abriu %s\n", p); exit(2); }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc(n + 1); if (fread(b, 1, n, f) != (size_t)n) exit(2); b[n] = 0; fclose(f); return b;
}
/* troca cada palavra mediump por highp (texto novo; a vkgl ignora o qualificador de precisao ao identificar o shader) */
static char *highp_of(const char *t) {
    char *o = malloc(strlen(t) + 64), *w = o;
    for (const char *p = t; *p;) {
        if (!strncmp(p, "mediump", 7)) { memcpy(w, "highp", 5); w += 5; p += 7; } else *w++ = *p++;
    }
    *w = 0;
    return o;
}
static void vk_log(void *u, const char *l) { (void)u; fprintf(stderr, "[vk] %s\n", l); }

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    uint32_t seed0 = argc > 2 ? (uint32_t)atoi(argv[2]) : 1;
    int reps = argc > 3 ? atoi(argv[3]) : 10;
    char *vs = slurp(argv[1], "k_vs.glsl"), *vsn = slurp(argv[1], "k_vs_nat.glsl"), *fs = slurp(argv[1], "k_fs_var.glsl"), *fsu = slurp(argv[1], "k_fs.glsl"),
         *bvs = slurp(argv[1], "k_blit_vs.glsl"), *cfs = slurp(argv[1], "k_copy_fs.glsl");
    if (!getenv("MEDIUMP")) { fs = highp_of(fs); fsu = highp_of(fsu); cfs = highp_of(cfs); }   /* o mediump do Mesa em software e fp16 de verdade: ver ESTADO_DO_PROJETO.md */
    PFNEGLGETPLATFORMDISPLAYEXTPROC gpd = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay dpy = gpd ? gpd(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL) : eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint M, m; if (!eglInitialize(dpy, &M, &m)) return 2;
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint ca[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE}; EGLConfig cfg; EGLint n;
    if (!eglChooseConfig(dpy, ca, &cfg, 1, &n) || n < 1) return 2;
    EGLint xa[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, xa);
    if (!eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) return 2;
    gl_scene_init_hidden();
    VkcCtx *vc = vkc_create("libvulkan.so.1", 1, 0, vk_log, NULL);
    if (!vc || vkc_pick_device(vc, 0) != 0 || vkc_make_device(vc, 0) != 0) { fprintf(stderr, "Vulkan indisponivel\n"); return 2; }
    if (vkgl_init_headless(vc, SW, SH) != 0) { fprintf(stderr, "vkgl: %s\n", vkgl_last_error()); return 2; }
    set_texts_gl(vs, vsn, fs, fsu, bvs, cfs);
    set_texts_vk(vs, vsn, fs, fsu, bvs, cfs);
    static const char *const names[5] = {"variantes de shader (VBOs, mipmaps, V/HV/NV)", "profundidade, mistura, mascara, culling, tesoura", "alvos encadeados, TexSubImage no alvo, limpeza parcial, mipmap", "buffers: SubData com copia ao escrever, orfandade", "clip control ZERO_TO_ONE (profundidade direta)"};
    int total = 0, exact = 0, noise = 0, bad = 0;
    static uint8_t a0[SW * SH * 4], a1[SW * SH * 4], b0[SW * SW * 4], b1[SW * SH * 4];
    for (int sc = 0; sc < 5; sc++) {
        int sc_exact = 0, sc_noise = 0, sc_bad = 0;
        for (int r = 0; r < reps; r++) {
            uint32_t seed = seed0 * 1000 + (uint32_t)sc * 100 + (uint32_t)r;
            memset(a0, 0, sizeof a0); memset(a1, 0, sizeof a1); memset(b0, 0, sizeof b0); memset(b1, 0, sizeof b1);
            scene_gl(sc, seed, a0, a1);
            scene_vk(sc, seed, b0, b1);
            if (vkgl_failed()) { printf("[FALHA] cena %d semente %u: a vkgl recusou: %s\n", sc, seed, vkgl_last_error()); return 1; }
            int px0 = 0, px1 = 0, worst = 0;
            for (int p = 0; p < SW * SH; p++) {
                int d0 = 0, d1 = 0;
                for (int c = 0; c < 4; c++) {
                    int e = abs((int)a0[p * 4 + c] - (int)b0[p * 4 + c]); if (e > d0) d0 = e;
                    e = abs((int)a1[p * 4 + c] - (int)b1[p * 4 + c]); if (e > d1) d1 = e;
                }
                if (d0 > 2) px0++;
                if (d1 > 2) px1++;
                if (d0 > worst) worst = d0;
                if (d1 > worst) worst = d1;
            }
            int bp = px0 + px1;
            total++;
            if (bp == 0) { exact++; sc_exact++; } else if (bp <= 4) { noise++; sc_noise++; } else {
                bad++; sc_bad++;
                printf("   [diverge] cena %d semente %u: %d pixels na tela, %d no alvo (maior diferenca %d)\n", sc, seed, px0, px1, worst);
                if (getenv("DUMP")) { int sh = 0; for (int p = 0; p < SW * SH && sh < 6; p++) { int d = 0; for (int c = 0; c < 4; c++) { int e = abs((int)a0[p*4+c] - (int)b0[p*4+c]); if (e > d) d = e; } if (d > 2) { sh++; printf("      (%d,%d) GL %3d %3d %3d %3d  VK %3d %3d %3d %3d\n", p % SW, p / SW, a0[p*4], a0[p*4+1], a0[p*4+2], a0[p*4+3], b0[p*4], b0[p*4+1], b0[p*4+2], b0[p*4+3]); } } }
            }
        }
        printf("cena %d (%s): %d exatas, %d com ruido (<=4 px), %d divergentes\n", sc, names[sc], sc_exact, sc_noise, sc_bad);
    }
    unsigned pipes, subs, passes; vkgl_stats(&pipes, &subs, &passes);
    printf("%d cenas: %d exatas, %d ruido, %d divergentes; vkgl: %u pipelines, %u submissoes, %u passes; mensagens da validacao: %u\n", total, exact, noise, bad, pipes, subs, passes, vc->validation_msgs);
    return bad || vc->validation_msgs ? 1 : 0;
}
