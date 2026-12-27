/* plat_android.c - platform layer for the Android build (takes the place of plat_host.c / plat_vita.c).
 *
 * What it provides, in the order of rt.h's "platform" section:
 *   - threads, mutexes, conditions, time        (pthreads, as plat_host.c)
 *   - log                                        (Android log + <data>/log.txt, the app shows its tail)
 *   - the disc: <data>/disc.iso is the file descriptor the app got from the Storage Access Framework
 *   - the pad: bits and sticks set by the app (touch screen / physical controller)
 *   - the GPU back end's window: EGL on the app's Surface (GsGpu_Init -> plat_gl_init, plat_gl_present)
 *   - sound: AAudio (opened with dlopen, so no API-level guards are needed at build time)
 *   - the JNI entry points of com.dbziw.game.Native
 */
#define _GNU_SOURCE
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <jni.h>
#include <pthread.h>
#include <sched.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <EGL/egl.h>
#include "rt.h"
#include "vk/vkselftest.h"
#ifdef IW_VK
#include "vk/vkhost.h"
void iw_gpu_select_vulkan(void);   /* iw_dispatch.c: gerado no build */
static void vk_try_start(void);
#endif

#define LOG_TAG "IW"

static int s_out_w = 960, s_out_h = 544;   /* the size of the picture handed to the screen (set by the app) */
static int s_want_vk;   /* Ajustes: renderizador Vulkan (experimental); o OpenGL ES e o padrao */
extern int g_iw_cpu_level;   /* iw_ai.c */

struct PlatMutex { pthread_mutex_t m; };
struct PlatCond { pthread_cond_t c; };
struct PlatThread { pthread_t t; void (*fn)(void *); void *arg; char name[16]; };


/* ------------------------------------------------------------------ the fast cores
   Heavy threads (the guest's "ee*", "game", "render", "draw", "gs") are kept on the fastest cluster of the CPU
   (the cores with the highest maximum frequency), when the app asks for it and the cluster can be told apart. */
extern void rt_log(const char *fmt, ...);
static int s_use_big;
static unsigned long s_big_mask;

static void detect_cores(void) {
    long n = sysconf(_SC_NPROCESSORS_CONF);
    if (n < 2 || n > 32)
        return;
    long f[32], top = 0;
    for (int i = 0; i < n; i++) {
        char p[96];
        snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", i);
        FILE *fp = fopen(p, "r");
        f[i] = 0;
        if (fp) {
            long v = 0;
            if (fscanf(fp, "%ld", &v) == 1)
                f[i] = v;
            fclose(fp);
        }
        if (f[i] > top)
            top = f[i];
    }
    if (top <= 0) {
        rt_log("cores: frequencies not readable: threads left to the system");
        return;
    }
    unsigned long m = 0;
    int cnt = 0;
    for (int i = 0; i < n; i++) {
        if (f[i] * 100 >= top * 98) {
            m |= 1ul << i;
            cnt++;
        }
    }
    if (cnt == 0 || cnt == n) {
        rt_log("cores: %d alike: threads left to the system", (int)n);
        return;
    }
    s_big_mask = m;
    rt_log("cores: %d, fast cluster mask 0x%lx (%ld MHz): heavy threads kept there", (int)n, m, top / 1000);
}

static void perf_apply(const char *name) {
    if (!s_use_big || !s_big_mask)
        return;
    int heavy = (name[0] == 'e' && name[1] == 'e') || !strcmp(name, "game") || !strcmp(name, "render") ||
                !strcmp(name, "draw") || !strcmp(name, "gs");
    if (!heavy)
        return;
    cpu_set_t set;
    CPU_ZERO(&set);
    for (int i = 0; i < 32; i++)
        if (s_big_mask & (1ul << i))
            CPU_SET(i, &set);
    sched_setaffinity(0, sizeof set, &set);
    setpriority(PRIO_PROCESS, (id_t)syscall(__NR_gettid), -6);   /* (may be refused: no harm) */
}

/* ------------------------------------------------------------------ threads, time */
static void *trampoline(void *p) {
    PlatThread *t = p;
    prctl(PR_SET_NAME, (unsigned long)t->name, 0, 0, 0);
    perf_apply(t->name);
    t->fn(t->arg);
    return NULL;
}

PlatThread *plat_thread_create(const char *name, void (*fn)(void *), void *arg, int stack_kb, int core) {
    (void)core;
    PlatThread *t = calloc(1, sizeof *t);
    t->fn = fn;
    t->arg = arg;
    snprintf(t->name, sizeof t->name, "%s", name ? name : "iw");
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, (size_t)(stack_kb < 1024 ? 1024 : stack_kb) * 1024);
    pthread_create(&t->t, &at, trampoline, t);
    return t;
}

PlatMutex *plat_mutex_create(void) {
    PlatMutex *m = calloc(1, sizeof *m);
    pthread_mutex_init(&m->m, NULL);
    return m;
}
void plat_mutex_lock(PlatMutex *m) { pthread_mutex_lock(&m->m); }
void plat_mutex_unlock(PlatMutex *m) { pthread_mutex_unlock(&m->m); }
PlatCond *plat_cond_create(void) {
    PlatCond *c = calloc(1, sizeof *c);
    pthread_cond_init(&c->c, NULL);
    return c;
}
void plat_cond_wait(PlatCond *c, PlatMutex *m) { pthread_cond_wait(&c->c, &m->m); }
int plat_cond_timedwait_us(PlatCond *c, PlatMutex *m, uint32_t us) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_nsec += (long)(us % 1000000) * 1000;
    ts.tv_sec += us / 1000000 + ts.tv_nsec / 1000000000;
    ts.tv_nsec %= 1000000000;
    return pthread_cond_timedwait(&c->c, &m->m, &ts) == ETIMEDOUT;
}
void plat_cond_signal(PlatCond *c) { pthread_cond_signal(&c->c); }
void plat_cond_broadcast(PlatCond *c) { pthread_cond_broadcast(&c->c); }

volatile uint64_t g_plat_vblank_us;   /* (no display clock followed: 0, as on the PC) */
uint64_t plat_time_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000u + (uint32_t)ts.tv_nsec / 1000u;
}
void plat_sleep_us(uint32_t us) { usleep(us); }
void plat_copy(void *dst, const void *src, size_t n) { memcpy(dst, src, n); }
void plat_thread_pin(const char *role) { (void)role; }

/* ------------------------------------------------------------------ data folder, log */
static char s_data[512] = ".";
const char *plat_data_dir(void) { return s_data; }

static FILE *s_logf;
void plat_log_flush(void) {}
void plat_log_write(const char *s, size_t n) {
    if (!n)
        return;
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "%.*s", (int)n, s);
    if (s_logf) {
        fwrite(s, 1, n, s_logf);
        fflush(s_logf);
    }
}

int plat_vsync_report(char *buf, int n, uint64_t wall_us) { (void)buf; (void)n; (void)wall_us; return 0; }
void plat_startup_report(void) {}
void plat_present_text(void) {}

void plat_init(void) {
    char p[600], q[600];
    snprintf(p, sizeof p, "%s/log.txt", s_data);
    snprintf(q, sizeof q, "%s/log_prev.txt", s_data);
    rename(p, q);   /* the previous run's log stays one run longer */
    s_logf = fopen(p, "a");
    if (s_use_big)
        detect_cores();
    rt_log("output %d x %d, resolution scale %s%%", s_out_w, s_out_h, getenv("IW_RES_PCT") ? getenv("IW_RES_PCT") : "(game setting)");
#ifdef IW_VK
    if (s_want_vk)
        vk_try_start();   /* antes de GsGpu_Init: escolhe o backend */
#else
    if (s_want_vk)
        rt_log("vk: este APK foi montado sem o renderizador Vulkan: usando o OpenGL ES");
#endif
}

/* ------------------------------------------------------------------ the pad (set by the app) */
uint32_t pad_script_buttons(void);
static volatile uint32_t s_pad_btn;
static volatile uint32_t s_pad_stk = 0x80808080u;   /* bytes: right x, right y, left x, left y */
uint32_t plat_pad_buttons(void) { return s_pad_btn | pad_script_buttons(); }
void plat_pad_sticks(uint8_t out[4]) {
    uint32_t v = s_pad_stk;
    out[0] = (uint8_t)(v & 255);
    out[1] = (uint8_t)((v >> 8) & 255);
    out[2] = (uint8_t)((v >> 16) & 255);
    out[3] = (uint8_t)((v >> 24) & 255);
}

volatile uint8_t g_render_where;
volatile uint64_t g_gpu_lat_sum;
volatile uint32_t g_gpu_lat_n, g_gpu_lat_max;

/* ------------------------------------------------------------------ memory and files */
void *plat_alloc_ram(size_t size) {
    void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? NULL : p;
}

/* <data>/disc.iso is the descriptor the app opened through the Storage Access Framework: no copy, no extraction */
static volatile int s_disc_fd = -1;

void *plat_file_open(const char *path) {
    int fd;
    size_t l = strlen(path);
    if (s_disc_fd >= 0 && l >= 9 && strcmp(path + l - 9, "/disc.iso") == 0)
        fd = dup(s_disc_fd);
    else
        fd = open(path, O_RDONLY);
    if (fd < 0)
        return NULL;
    int *p = malloc(sizeof *p);
    *p = fd;
    return p;
}
long plat_file_pread(void *f, void *buf, size_t n, uint64_t off) { return (long)pread(*(int *)f, buf, n, (off_t)off); }
void plat_file_close(void *f) {
    close(*(int *)f);
    free(f);
}
int plat_list_dir(const char *dir, int (*cb)(const char *name, uint64_t size, int is_dir, void *u), void *u) {
    DIR *d = opendir(dir);
    if (!d)
        return -1;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.')
            continue;
        char p[1024];
        struct stat st;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (stat(p, &st) != 0)
            continue;
        if (cb(e->d_name, (uint64_t)st.st_size, S_ISDIR(st.st_mode), u))
            break;
    }
    closedir(d);
    return 0;
}

/* ------------------------------------------------------------------ EGL on the app's Surface */

static pthread_mutex_t s_win_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t s_win_cv = PTHREAD_COND_INITIALIZER;
static ANativeWindow *s_win;      /* the Surface's window, set by the app (a reference is held) */
static unsigned s_win_gen;        /* bumped at every change */

static EGLDisplay s_dpy = EGL_NO_DISPLAY;
static EGLContext s_ctx = EGL_NO_CONTEXT;
static EGLSurface s_surf = EGL_NO_SURFACE;
static EGLConfig s_cfg;
static unsigned s_surf_gen;
static volatile uint32_t s_frames;   /* pictures swapped (the app hides its log once they come) */
static volatile int s_paused;        /* set by the app's pause menu: the next picture waits here */

static int egl_context_init(void) {
    if (s_ctx != EGL_NO_CONTEXT)
        return 0;
    s_dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint maj, min;
    if (s_dpy == EGL_NO_DISPLAY || !eglInitialize(s_dpy, &maj, &min)) {
        rt_log("EGL: eglInitialize failed");
        return -1;
    }
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint ca[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8,
                   EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 0, EGL_NONE};   /* a tela so recebe a imagem pronta: sem profundidade, menos trabalho para a GPU */
    EGLint n = 0;
    if (!eglChooseConfig(s_dpy, ca, &s_cfg, 1, &n) || !n) {
        rt_log("EGL: no suitable configuration");
        return -1;
    }
    EGLint cta[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    s_ctx = eglCreateContext(s_dpy, s_cfg, EGL_NO_CONTEXT, cta);
    if (s_ctx == EGL_NO_CONTEXT) {
        rt_log("EGL: eglCreateContext failed (0x%x)", (unsigned)eglGetError());
        return -1;
    }
    rt_log("EGL %d.%d: %s", (int)maj, (int)min, eglQueryString(s_dpy, EGL_VENDOR));
    return 0;
}

/* make the EGL surface belong to the app's current window; waits while there is none (the app is in the
   background: the game thread simply stops here until the Surface is back) */
static void egl_attach(void) {
    for (;;) {
        ANativeWindow *w;
        unsigned gen;
        pthread_mutex_lock(&s_win_mx);
        w = s_win;
        gen = s_win_gen;
        pthread_mutex_unlock(&s_win_mx);
        if (w && s_surf != EGL_NO_SURFACE && gen == s_surf_gen)
            return;
        if (s_surf != EGL_NO_SURFACE) {
            eglMakeCurrent(s_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, s_ctx);
            eglDestroySurface(s_dpy, s_surf);
            s_surf = EGL_NO_SURFACE;
        }
        if (!w) {
            pthread_mutex_lock(&s_win_mx);
            while (!s_win)
                pthread_cond_wait(&s_win_cv, &s_win_mx);
            pthread_mutex_unlock(&s_win_mx);
            continue;
        }
        s_surf = eglCreateWindowSurface(s_dpy, s_cfg, (EGLNativeWindowType)w, NULL);
        if (s_surf == EGL_NO_SURFACE) {
            rt_log("EGL: eglCreateWindowSurface failed (0x%x)", (unsigned)eglGetError());
            usleep(100000);
            continue;
        }
        s_surf_gen = gen;
        eglMakeCurrent(s_dpy, s_surf, s_surf, s_ctx);
        eglSwapInterval(s_dpy, 1);
        EGLint sw = 0, sh = 0;
        eglQuerySurface(s_dpy, s_surf, EGL_WIDTH, &sw);
        eglQuerySurface(s_dpy, s_surf, EGL_HEIGHT, &sh);
        rt_log("EGL: surface %d x %d", (int)sw, (int)sh);
        return;
    }
}

static void egl_swap(void) {
    if (!eglSwapBuffers(s_dpy, s_surf)) {
        EGLint e = eglGetError();
        if (e == EGL_BAD_SURFACE || e == EGL_BAD_NATIVE_WINDOW || e == EGL_BAD_ALLOC) {
            eglMakeCurrent(s_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, s_ctx);
            eglDestroySurface(s_dpy, s_surf);
            s_surf = EGL_NO_SURFACE;
        } else if (e == EGL_CONTEXT_LOST) {
            rt_log("EGL: context lost");
        }
    }
    s_frames++;
}

/* the GPU back end (gpu/gs_gles.c) */
int plat_gl_init(void) {
    if (egl_context_init() != 0)
        return -1;
    egl_attach();
    return 0;
}
void plat_gl_screen(int *w, int *h) { *w = s_out_w; *h = s_out_h; }
void *plat_gl_proc(const char *name) { return (void *)eglGetProcAddress(name); }
void plat_gl_present(int w, int h) {
    (void)w; (void)h;
    while (s_paused)
        usleep(5000);
    egl_attach();
    egl_swap();
}

/* the CPU renderer is not part of this build (BT3_GS is always "gpu"): gs_core never calls this */
void plat_present_picture(const uint32_t *rgba, int w, int h) { (void)rgba; (void)w; (void)h; }

/* ------------------------------------------------------------------ sound: AAudio through dlopen */
typedef struct AAStream AAStream;
typedef struct AABuilder AABuilder;
static int (*p_createBuilder)(AABuilder **);
static void (*p_setDirection)(AABuilder *, int);
static void (*p_setSampleRate)(AABuilder *, int);
static void (*p_setChannelCount)(AABuilder *, int);
static void (*p_setFormat)(AABuilder *, int);
static int (*p_openStream)(AABuilder *, AAStream **);
static int (*p_deleteBuilder)(AABuilder *);
static int (*p_requestStart)(AAStream *);
static int (*p_write)(AAStream *, const void *, int, int64_t);
static AAStream *s_aa;
static int s_grain, s_rate;
static uint64_t s_next_us;

int plat_audio_open(int rate, int grain) {
    s_rate = rate;
    s_grain = grain;
    s_next_us = plat_time_us();
    void *lib = dlopen("libaaudio.so", RTLD_NOW);
    if (!lib) {
        rt_log("audio: libaaudio.so not available (sound off, paced by the clock)");
        return 0;
    }
    p_createBuilder = (int (*)(AABuilder **))dlsym(lib, "AAudio_createStreamBuilder");
    p_setDirection = (void (*)(AABuilder *, int))dlsym(lib, "AAudioStreamBuilder_setDirection");
    p_setSampleRate = (void (*)(AABuilder *, int))dlsym(lib, "AAudioStreamBuilder_setSampleRate");
    p_setChannelCount = (void (*)(AABuilder *, int))dlsym(lib, "AAudioStreamBuilder_setChannelCount");
    p_setFormat = (void (*)(AABuilder *, int))dlsym(lib, "AAudioStreamBuilder_setFormat");
    p_openStream = (int (*)(AABuilder *, AAStream **))dlsym(lib, "AAudioStreamBuilder_openStream");
    p_deleteBuilder = (int (*)(AABuilder *))dlsym(lib, "AAudioStreamBuilder_delete");
    p_requestStart = (int (*)(AAStream *))dlsym(lib, "AAudioStream_requestStart");
    p_write = (int (*)(AAStream *, const void *, int, int64_t))dlsym(lib, "AAudioStream_write");
    if (!p_createBuilder || !p_setDirection || !p_setSampleRate || !p_setChannelCount || !p_setFormat ||
        !p_openStream || !p_deleteBuilder || !p_requestStart || !p_write) {
        rt_log("audio: AAudio symbols missing (sound off)");
        return 0;
    }
    AABuilder *b = NULL;
    if (p_createBuilder(&b) != 0 || !b)
        return 0;
    p_setDirection(b, 0);            /* AAUDIO_DIRECTION_OUTPUT */
    p_setSampleRate(b, rate);
    p_setChannelCount(b, 2);
    p_setFormat(b, 1);               /* AAUDIO_FORMAT_PCM_I16 */
    int r = p_openStream(b, &s_aa);
    p_deleteBuilder(b);
    if (r != 0 || !s_aa) {
        rt_log("audio: AAudio open failed (%d): sound off", r);
        s_aa = NULL;
        return 0;
    }
    p_requestStart(s_aa);
    rt_log("audio: AAudio %d Hz, grain %d frames", rate, grain);
    return 0;
}

/* one grain; blocks until it is taken (AAudio's blocking write; without a stream, paced by the clock) */
void plat_audio_output(const int16_t *frames) {
    if (s_aa) {
        int w = p_write(s_aa, frames, s_grain, 200000000LL);
        if (w >= 0)
            return;
        rt_log("audio: write error %d: sound off", w);
        s_aa = NULL;
        s_next_us = plat_time_us();
    }
    s_next_us += (uint64_t)s_grain * 1000000u / (uint64_t)s_rate;
    uint64_t now = plat_time_us();
    if (s_next_us > now)
        plat_sleep_us((uint32_t)(s_next_us - now));
    else if (now - s_next_us > 200000)
        s_next_us = now;
}

/* ------------------------------------------------------------------ reports the Vita fills in (nothing here) */
int plat_cpu_report(char *buf, int n, uint64_t wall_us) { (void)buf; (void)n; (void)wall_us; return 0; }
void plat_ab_apply(uint32_t mask2) { (void)mask2; }
void plat_pmon_thread(int who) { (void)who; }
void plat_pmon_tick(int who) { (void)who; }
void plat_pmon_report(double secs) { (void)secs; }
void plat_pgo_tick(void) {}

/* ------------------------------------------------------------------ JNI: com.dbziw.game.Native */
int iw_main(int argc, char **argv);
extern uint64_t g_launch_us;

static volatile int s_state;   /* 0 not started, 1 running, 2 ended */
static pthread_t s_game_thread;

static void *game_main(void *arg) {
    (void)arg;
    static char *argv[] = {"iw", NULL};
    g_launch_us = plat_time_us();
    perf_apply("game");
    int rc = iw_main(1, argv);
    __android_log_print(ANDROID_LOG_INFO, LOG_TAG, "iw_main returned %d", rc);
    s_state = 2;
    return NULL;
}

JNIEXPORT void JNICALL Java_com_dbziw_game_Native_init(JNIEnv *env, jclass cls, jstring dir, jint outW, jint outH,
                                                       jint resPct, jint bigCores, jint ipuThread, jint shaderCache) {
    (void)cls;
    const char *d = (*env)->GetStringUTFChars(env, dir, NULL);
    if (d) {
        snprintf(s_data, sizeof s_data, "%s", d);
        (*env)->ReleaseStringUTFChars(env, dir, d);
    }
    setenv("IW_DATA", s_data, 1);
    setenv("BT3_GS", "gpu", 1);   /* the GL back end (gpu/gs_gles.c) */
    if (outW >= 320 && outW <= 3840 && outH >= 180 && outH <= 2160) {
        s_out_w = (int)outW;
        s_out_h = (int)outH;
    }
    if (resPct >= 25 && resPct <= 400) {
        char b[16];
        snprintf(b, sizeof b, "%d", (int)resPct);
        setenv("IW_RES_PCT", b, 1);   /* read by gpu/gs_gles.c (patched in the build): % of the output size */
    }
    s_use_big = bigCores ? 1 : 0;
    if (!shaderCache)
        setenv("IW_SHADER_CACHE", "0", 1);   /* gpu/gs_gles.c (patched in the build): keep no compiled programs */
    if (ipuThread)
        setenv("IW_IPU_THREAD", "1", 1);   /* the movies' MPEG decode on a thread of its own */
}

JNIEXPORT void JNICALL Java_com_dbziw_game_Native_setPaused(JNIEnv *env, jclass cls, jboolean paused) {
    (void)env; (void)cls;
    s_paused = paused ? 1 : 0;
}

JNIEXPORT void JNICALL Java_com_dbziw_game_Native_setSurface(JNIEnv *env, jclass cls, jobject surface) {
    (void)cls;
    ANativeWindow *nw = surface ? ANativeWindow_fromSurface(env, surface) : NULL;
    pthread_mutex_lock(&s_win_mx);
    ANativeWindow *old = s_win;
    s_win = nw;
    s_win_gen++;
    pthread_cond_broadcast(&s_win_cv);
    pthread_mutex_unlock(&s_win_mx);
    if (old)
        ANativeWindow_release(old);
}

/* 1: ISO 9660 image (sector 16 holds "CD001"), 0: not one, -1: unreadable */
JNIEXPORT jint JNICALL Java_com_dbziw_game_Native_checkDisc(JNIEnv *env, jclass cls, jint fd) {
    (void)env; (void)cls;
    uint8_t pvd[2048];
    ssize_t n = pread((int)fd, pvd, sizeof pvd, (off_t)16 * 2048);
    if (n < (ssize_t)sizeof pvd)
        return -1;
    return memcmp(pvd + 1, "CD001", 5) == 0 ? 1 : 0;
}

JNIEXPORT void JNICALL Java_com_dbziw_game_Native_setDisc(JNIEnv *env, jclass cls, jint fd) {
    (void)env; (void)cls;
    s_disc_fd = (int)fd;
}

JNIEXPORT jint JNICALL Java_com_dbziw_game_Native_start(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    if (s_state != 0)
        return 0;
    s_state = 1;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 16u * 1024u * 1024u);
    if (pthread_create(&s_game_thread, &at, game_main, NULL) != 0) {
        s_state = 0;
        return -1;
    }
    return 0;
}

JNIEXPORT void JNICALL Java_com_dbziw_game_Native_setPad(JNIEnv *env, jclass cls, jint buttons, jint rx, jint ry,
                                                         jint lx, jint ly) {
    (void)env; (void)cls;
    s_pad_btn = (uint32_t)buttons;
    s_pad_stk = ((uint32_t)rx & 255u) | (((uint32_t)ry & 255u) << 8) | (((uint32_t)lx & 255u) << 16) |
                (((uint32_t)ly & 255u) << 24);
}

JNIEXPORT jint JNICALL Java_com_dbziw_game_Native_frames(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    return (jint)s_frames;
}

JNIEXPORT jint JNICALL Java_com_dbziw_game_Native_state(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    return (jint)s_state;
}

/* ------------------------------------------------------------------ the Vulkan self-test (does not touch the game or OpenGL) */
static char s_vkbuf[16384];
static size_t s_vklen;

static void vk_logline(void *u, const char *line) {
    (void)u;
    size_t n = strlen(line);
    if (s_vklen + n + 2 < sizeof s_vkbuf) {
        memcpy(s_vkbuf + s_vklen, line, n);
        s_vklen += n;
        s_vkbuf[s_vklen++] = '\n';
        s_vkbuf[s_vklen] = 0;
    }
    rt_log("vk: %s", line);
}

/* O driver Vulkan personalizado escolhido nos Ajustes (Native.setGpuDriver). A libvulkan dele e aberta por libvkdrv.so
 * (libadrenotools), uma biblioteca separada: sem ela, ou se o driver falhar, o vkcore usa a libvulkan do sistema. */
static char s_drv_hooks[1024], s_drv_dir[1024], s_drv_lib[256];

static void *iw_vk_open_custom(void *user, const char *libname) {
    (void)user;
    (void)libname;
    char b[700];
    if (!s_drv_dir[0] || !s_drv_lib[0])
        return NULL;
    void *h = dlopen("libvkdrv.so", RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        snprintf(b, sizeof b, "driver personalizado: libvkdrv.so nao carregou (%s)", dlerror());
        vk_logline(NULL, b);
        return NULL;
    }
    int (*abi)(void) = (int (*)(void))dlsym(h, "iw_vkdrv_abi");
    void *(*open_fn)(const char *, const char *, const char *) = (void *(*)(const char *, const char *, const char *))dlsym(h, "iw_vkdrv_open");
    const char *(*err_fn)(void) = (const char *(*)(void))dlsym(h, "iw_vkdrv_error");
    if (!abi || abi() != 1 || !open_fn) {
        vk_logline(NULL, "driver personalizado: libvkdrv.so de uma versao que o jogo nao conhece");
        return NULL;
    }
    void *vk = open_fn(s_drv_hooks, s_drv_dir, s_drv_lib);
    if (!vk) {
        snprintf(b, sizeof b, "driver personalizado %s: %s", s_drv_lib, err_fn && err_fn()[0] ? err_fn() : "falhou sem detalhe");
        vk_logline(NULL, b);
        return NULL;
    }
    snprintf(b, sizeof b, "driver personalizado: %s%s%s", s_drv_dir, s_drv_dir[strlen(s_drv_dir) - 1] == '/' ? "" : "/", s_drv_lib);
    vk_logline(NULL, b);
    return vk;
}

static void copy_jstring(JNIEnv *env, jstring js, char *dst, size_t cap) {
    dst[0] = 0;
    if (!js)
        return;
    const char *u = (*env)->GetStringUTFChars(env, js, NULL);
    if (u) {
        snprintf(dst, cap, "%s", u);
        (*env)->ReleaseStringUTFChars(env, js, u);
    }
}

/* hooks = applicationInfo.nativeLibraryDir; dir = files/drivers/<id>; lib = nome do .so. Vazios/null: driver do sistema. */
JNIEXPORT void JNICALL Java_com_dbziw_game_Native_setGpuDriver(JNIEnv *env, jclass cls, jstring hooks, jstring dir, jstring lib) {
    (void)cls;
    copy_jstring(env, hooks, s_drv_hooks, sizeof s_drv_hooks);
    copy_jstring(env, dir, s_drv_dir, sizeof s_drv_dir);
    copy_jstring(env, lib, s_drv_lib, sizeof s_drv_lib);
    rt_log("vk: driver Vulkan escolhido: %s", s_drv_dir[0] && s_drv_lib[0] ? s_drv_lib : "(do sistema)");
}

JNIEXPORT void JNICALL Java_com_dbziw_game_Native_setRenderer(JNIEnv *env, jclass cls, jint vulkan) {
    (void)env; (void)cls;
    s_want_vk = vulkan ? 1 : 0;
}

JNIEXPORT void JNICALL Java_com_dbziw_game_Native_setCpuLevel(JNIEnv *env, jclass cls, jint level) {
    (void)env; (void)cls;
    g_iw_cpu_level = level;
}

#ifdef IW_VK
/* ------------------------------------------------------------------ o renderizador Vulkan do jogo
 * <data>/vulkan_testando.txt: existe desde antes de iniciar ate o 120o quadro na tela. Se ainda existir ao abrir o jogo, a vez
 * anterior com Vulkan fechou antes disso. <data>/vulkan_falhou.txt: o motivo; com ele presente o jogo usa o OpenGL ES (os Ajustes
 * apagam os dois quando o usuario liga o Vulkan de novo). */
#define VK_OK_FRAMES 120
static int s_vk_frames;

static void vk_path(char *p, size_t n, const char *name) { snprintf(p, n, "%s/%s", s_data, name); }
static void vk_note(const char *name, const char *text) {
    char p[600];
    vk_path(p, sizeof p, name);
    FILE *f = fopen(p, "w");
    if (f) {
        fputs(text, f);
        fputc('\n', f);
        fclose(f);
    }
}
static void vk_clear(const char *name) {
    char p[600];
    vk_path(p, sizeof p, name);
    unlink(p);
}
static int vk_exists(const char *name) {
    char p[600];
    vk_path(p, sizeof p, name);
    return access(p, F_OK) == 0;
}

/* a janela atual, com uma referencia propria (setSurface pode solta-la na thread da interface) */
static void *vkop_window(void *u, unsigned *gen, int wait) {
    (void)u;
    pthread_mutex_lock(&s_win_mx);
    while (wait && !s_win)
        pthread_cond_wait(&s_win_cv, &s_win_mx);
    ANativeWindow *w = s_win;
    if (w)
        ANativeWindow_acquire(w);
    *gen = s_win_gen;
    pthread_mutex_unlock(&s_win_mx);
    return w;
}
static void vkop_release(void *u, void *w) { (void)u; ANativeWindow_release((ANativeWindow *)w); }
static int vkop_surface(VkcCtx *c, void *w) { return vkc_surface_android(c, w); }
static void vkop_before_present(void *u) {
    (void)u;
    while (s_paused)
        usleep(5000);
}
static void vkop_presented(void *u) {
    (void)u;
    s_frames++;
    if (s_frames % 600 == 0) {   /* no fim do log fica claro qual renderizador estava em uso */
        unsigned pipes, subs, passes;
        vkgl_stats(&pipes, &subs, &passes);
        rt_log("vk: %u quadros, %u pipelines, %u submissoes, %u passes", (unsigned)s_frames, pipes, subs, passes);
        vkgl_save_cache();
    }
    if (s_vk_frames < VK_OK_FRAMES && ++s_vk_frames == VK_OK_FRAMES) {
        vk_clear("vulkan_testando.txt");
        rt_log("vk: %d quadros na tela: renderizador Vulkan funcionando", VK_OK_FRAMES);
    }
}
static void vkop_failed(void *u, const char *why) {
    (void)u;
    rt_log("vk: FALHOU durante o jogo: %s (feche e abra o jogo: ele volta ao OpenGL ES)", why);
    vk_note("vulkan_falhou.txt", why);
    vk_clear("vulkan_testando.txt");
}
static void vk_game_log(void *u, const char *line) {
    (void)u;
    rt_log("vk: %s", line);
}

static void vk_try_start(void) {
    if (vk_exists("vulkan_falhou.txt")) {
        rt_log("vk: o Vulkan falhou antes (Ajustes > Avancado: desligue e ligue para tentar de novo): usando o OpenGL ES");
        return;
    }
    if (vk_exists("vulkan_testando.txt")) {
        rt_log("vk: a ultima vez com Vulkan fechou antes de %d quadros: usando o OpenGL ES", VK_OK_FRAMES);
        vk_note("vulkan_falhou.txt", "a ultima execucao com Vulkan fechou antes de mostrar a imagem");
        vk_clear("vulkan_testando.txt");
        return;
    }
    vk_note("vulkan_testando.txt", "iniciando");
    vkc_set_opener(s_drv_dir[0] && s_drv_lib[0] ? iw_vk_open_custom : NULL, NULL);
    char cache[600];
    vk_path(cache, sizeof cache, "vulkan_pipelines.bin");
    vkgl_set_cache(cache);
    static const VkHostOps ops = {vkop_window, vkop_release, vkop_surface, vkop_before_present, vkop_presented, vkop_failed, NULL};
    char why[256] = "";
    if (vkhost_start(&ops, "libvulkan.so", s_out_w, s_out_h, 0, vk_game_log, NULL, why, sizeof why) != 0) {
        rt_log("vk: nao iniciou (%s): usando o OpenGL ES", why);
        vk_note("vulkan_falhou.txt", why);
        vk_clear("vulkan_testando.txt");
        return;
    }
    iw_gpu_select_vulkan();
    rt_log("vk: renderizador Vulkan escolhido");
}
#endif

JNIEXPORT jstring JNICALL Java_com_dbziw_game_Native_vkSelfTest(JNIEnv *env, jclass cls, jobject surface) {
    (void)cls;
    s_vklen = 0;
    s_vkbuf[0] = 0;
    vkc_set_opener(s_drv_dir[0] && s_drv_lib[0] ? iw_vk_open_custom : NULL, NULL);
    ANativeWindow *w = surface ? ANativeWindow_fromSurface(env, surface) : NULL;
    VkcSelftestOpts o;
    memset(&o, 0, sizeof o);
    o.libname = "libvulkan.so";
    o.validate = 0;
    o.surface_kind = w ? VKC_SURFACE_ANDROID : VKC_SURFACE_NONE;
    o.window = w;
    int fails = vkc_selftest(&o, vk_logline, NULL);
    if (w)
        ANativeWindow_release(w);
    vk_logline(NULL, fails == 0 ? "RESULTADO: TUDO CERTO" : "RESULTADO: HA FALHAS (veja as linhas [FALHA])");
    return (*env)->NewStringUTF(env, s_vkbuf);
}
