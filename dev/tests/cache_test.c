/* teste do cache de shaders com um driver OpenGL ES real (llvmpipe), usando o MESMO bloco que vai para o jogo */
#define _GNU_SOURCE
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

static void rt_log(const char *fmt, ...) { va_list ap; va_start(ap, fmt); printf("   log: "); vprintf(fmt, ap); printf("\n"); va_end(ap); }
static uint64_t rt_now_us(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (uint64_t)ts.tv_sec * 1000000u + ts.tv_nsec / 1000u; }
static void *plat_gl_proc(const char *n) { return (void *)eglGetProcAddress(n); }
const char *plat_data_dir(void) { return "/tmp/glt/data"; }
static GLuint program_compile(const char *vs, const char *fs, int blit);
#include "../../tools/shader_cache_block.inc"

static GLuint program_compile(const char *vs, const char *fs, int blit) {
    (void)blit;
    GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER), p = glCreateProgram();
    glShaderSource(v, 1, &vs, NULL); glCompileShader(v); glShaderSource(f, 1, &fs, NULL); glCompileShader(f);
    glAttachShader(p, v); glAttachShader(p, f); glBindAttribLocation(p, 0, "p"); glLinkProgram(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    return ok ? p : 0;
}

static const char *VS = "attribute vec2 p; void main() { gl_Position = vec4(p, 0.0, 1.0); }";
static const char *FS = "precision mediump float; uniform vec4 c; void main() { gl_FragColor = c; }";
static int passed, failed;
#define CHECK(name, cond) do { int ok_ = (cond); printf("[%s] %s\n", ok_ ? "OK" : "FALHA", name); if (ok_) passed++; else failed++; } while (0)

static int draw_and_check(GLuint p) {
    if (!p) return 0;
    glViewport(0, 0, 16, 16); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(p);
    glUniform4f(glGetUniformLocation(p, "c"), 0.0f, 1.0f, 0.0f, 1.0f);
    float tri[6] = {-1, -1, 3, -1, -1, 3};
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, tri);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    unsigned char px[4]; glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    return px[0] == 0 && px[1] == 255 && px[2] == 0 && px[3] == 255;
}
static void new_process(void) { s_acache = -1; s_ahit = s_amiss = 0; s_getbin = NULL; s_putbin = NULL; }
static int nfiles(void) { char cmd[200]; snprintf(cmd, sizeof cmd, "ls %s/shaders/*.bin 2>/dev/null | wc -l", plat_data_dir()); FILE *f = popen(cmd, "r"); int n = 0; if (f) { if (fscanf(f, "%d", &n) != 1) n = 0; pclose(f); } return n; }

int main(void) {
    system("rm -rf /tmp/glt/data && mkdir -p /tmp/glt/data");
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY); EGLint a, b; if (!eglInitialize(d, &a, &b)) { puts("sem EGL"); return 2; }
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint ca[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE}; EGLConfig cfg; EGLint n;
    eglChooseConfig(d, ca, &cfg, 1, &n);
    EGLint pa[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE}; EGLSurface s = eglCreatePbufferSurface(d, cfg, pa);
    EGLint cta[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE}; EGLContext c = eglCreateContext(d, cfg, EGL_NO_CONTEXT, cta);
    eglMakeCurrent(d, s, s, c);

    puts("--- 1. primeiro uso: compila e grava");
    GLuint p = program_cached(VS, FS, 0);
    CHECK("programa compilado funciona (pixel verde)", draw_and_check(p));
    CHECK("gravou 1 arquivo em shaders/", nfiles() == 1 && s_amiss == 1 && s_ahit == 0);
    puts("--- 2. 'novo processo': carrega do cache");
    new_process();
    GLuint p2 = program_cached(VS, FS, 0);
    CHECK("programa vindo do cache funciona (pixel verde)", draw_and_check(p2));
    CHECK("foi carregado do cache (1 acerto, 0 compilacoes)", s_ahit == 1 && s_amiss == 0);
    puts("--- 3. chaves diferentes dao arquivos diferentes");
    new_process();
    GLuint p3 = program_cached(VS, FS, 1);
    CHECK("outra chave (blit) compila e grava de novo", p3 && s_amiss == 1 && nfiles() == 2);
    puts("--- 4. arquivo truncado");
    system("for f in /tmp/glt/data/shaders/*.bin; do head -c 40 \"$f\" > \"$f.t\" && mv \"$f.t\" \"$f\"; done");
    new_process();
    GLuint p4 = program_cached(VS, FS, 0);
    CHECK("arquivo truncado: cai na compilacao e o programa funciona", draw_and_check(p4) && s_amiss == 1 && s_ahit == 0);
    puts("--- 5. formato de binario errado");
    new_process();
    {   /* troca o campo de formato do arquivo valido por um numero sem sentido */
        char path[700]; snprintf(path, sizeof path, "%s/%016llx.bin", s_adir[0] ? s_adir : "/tmp/glt/data/shaders", 0ull); (void)path;
        system("for f in /tmp/glt/data/shaders/*.bin; do python3 -c \"import sys,struct; d=bytearray(open(sys.argv[1],'rb').read()); d[4:8]=struct.pack('<I',0x12345678); open(sys.argv[1],'wb').write(d)\" \"$f\"; done");
    }
    new_process();
    GLuint p5 = program_cached(VS, FS, 0);
    CHECK("formato invalido: o programa funciona (cache descartado ou aceito pelo driver)", draw_and_check(p5));
    puts("--- 6. desligado por IW_SHADER_CACHE=0");
    setenv("IW_SHADER_CACHE", "0", 1);
    new_process();
    int before = nfiles();
    GLuint p6 = program_cached(VS, FS, 0);
    CHECK("com o cache desligado, compila direto e nao toca nos arquivos", draw_and_check(p6) && nfiles() == before && s_acache == 0);
    printf("=== %d passaram, %d falharam ===\n", passed, failed);
    return failed;
}
