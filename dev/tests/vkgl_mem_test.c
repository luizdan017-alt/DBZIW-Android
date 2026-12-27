/* Subalocador de imagens e anel de envio da vkgl: milhares de texturas criadas, apagadas e recriadas, conteudo conferido por
 * leitura; envios grandes repetidos. Lavapipe com validacao ligada. */
#include "vkgl_rename.h"
#include <GLES2/gl2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vkgl.h"

#define N 5000
static GLuint tex[N];
static int dim[N], seed[N];
static uint32_t px(int s, int i) { return (uint32_t)(s * 2654435761u + (uint32_t)i * 40503u) | 0xFF000000u; }

static void make(int k) {
    static uint32_t buf[256 * 256];
    int d = 1 << (rand() % 8 + 1);   /* 2..256 */
    dim[k] = d;
    seed[k] = rand();
    for (int i = 0; i < d * d; i++) buf[i] = px(seed[k], i);
    glGenTextures(1, &tex[k]);
    glBindTexture(GL_TEXTURE_2D, tex[k]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, d, d, 0, GL_RGBA, GL_UNSIGNED_BYTE, buf);
}

static int check(int k) {
    static uint32_t got[256 * 256];
    GLuint f;
    glGenFramebuffers(1, &f);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[k], 0);
    glReadPixels(0, 0, dim[k], dim[k], GL_RGBA, GL_UNSIGNED_BYTE, got);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &f);
    for (int i = 0; i < dim[k] * dim[k]; i++)
        if (got[i] != px(seed[k], i)) return 1;
    return 0;
}

int main(void) {
    VkcCtx *c = vkc_create("libvulkan.so.1", 1, 0, NULL, NULL);
    if (!c || vkc_pick_device(c, 0) || vkc_make_device(c, 0) || vkgl_init_headless(c, 64, 64)) { printf("sem Vulkan\n"); return 2; }
    srand(7);
    for (int k = 0; k < N; k++) { make(k); if (k % 200 == 199) glFlush(); }
    int bad = 0;
    for (int round = 0; round < 12; round++) {
        for (int i = 0; i < 1500; i++) {
            int k = rand() % N;
            glDeleteTextures(1, &tex[k]);
            make(k);
            if (i % 100 == 99) glFlush();
        }
        for (int i = 0; i < 40; i++) bad += check(rand() % N);
    }
    /* envios maiores que a pagina de 8 MB, repetidos */
    static uint8_t big[12u << 20];
    GLuint b;
    glGenBuffers(1, &b);
    glBindBuffer(GL_ARRAY_BUFFER, b);
    for (int i = 0; i < 300; i++) { glBufferData(GL_ARRAY_BUFFER, sizeof big, big, GL_STREAM_DRAW);
        glBindTexture(GL_TEXTURE_2D, tex[0]); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, big); glFlush(); }
    { FILE *st = fopen("/proc/self/status", "r"); char l[128]; while (st && fgets(l, sizeof l, st)) if (!strncmp(l, "VmHWM", 5)) printf("pico de memoria do processo: %s", l + 6); if (st) fclose(st); }
    unsigned peak = vkgl_alloc_peak();
    int ok = !bad && !vkgl_failed() && !c->validation_msgs && peak < 200;
    printf("%d texturas: conteudo errado %d | alocacoes de imagem (pico) %u | falhou %d | validacao %u | %s\n", N, bad, peak, vkgl_failed(), c->validation_msgs, ok ? "OK" : "FALHA");
    return ok ? 0 : 1;
}
