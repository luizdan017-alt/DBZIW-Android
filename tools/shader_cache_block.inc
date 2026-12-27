#if defined(__ANDROID__) || defined(IW_SHADER_CACHE_TEST)
/* ---- (Android build) The programs kept as the driver made them, in <data>/shaders, one file a program.
   A shader the game meets for the first time is linked while it draws, and on the phone that takes tens of
   milliseconds each: a hitch every time an effect shows up for the first time, at every start. Here the link
   result is kept (GL_OES_get_program_binary) and loaded at the next start. A file that does not load (a new
   driver, a damaged file) is dropped and the program is compiled as before. IW_SHADER_CACHE=0 turns this off. ---- */
#include <sys/stat.h>
const char *plat_data_dir(void);
#define IW_PROGRAM_BINARY_LENGTH_OES 0x8741
typedef void (*iw_getbin_fn)(GLuint, GLsizei, GLsizei *, GLenum *, void *);
typedef void (*iw_putbin_fn)(GLuint, GLenum, const void *, GLint);
static iw_getbin_fn s_getbin;
static iw_putbin_fn s_putbin;
static int s_acache = -1;   /* -1: not looked at yet, 0: off, 1: on */
static uint64_t s_aseed;
static char s_adir[600];
static unsigned s_ahit, s_amiss;

static uint64_t acache_fnv(uint64_t h, const char *s) {
    if (!s)
        s = "";
    for (; *s; s++)
        h = (h ^ (uint8_t)*s) * 1099511628211ull;
    return (h ^ 0xFFu) * 1099511628211ull;
}

static void acache_init(void) {
    s_acache = 0;
    const char *e = getenv("IW_SHADER_CACHE");
    if (e && atoi(e) == 0) {
        rt_log("GPU: shader cache off (IW_SHADER_CACHE=0)");
        return;
    }
    const char *ext = (const char *)glGetString(GL_EXTENSIONS);
    if (!ext || !strstr(ext, "GL_OES_get_program_binary")) {
        rt_log("GPU: no GL_OES_get_program_binary: every shader is compiled at each start");
        return;
    }
    s_getbin = (iw_getbin_fn)plat_gl_proc("glGetProgramBinaryOES");
    s_putbin = (iw_putbin_fn)plat_gl_proc("glProgramBinaryOES");
    if (!s_getbin || !s_putbin) {
        rt_log("GPU: the program binary functions are missing: every shader is compiled at each start");
        return;
    }
    uint64_t h = 1469598103934665603ull ^ 0x6977736133ull;   /* (change the constant to drop every kept program) */
    h = acache_fnv(h, (const char *)glGetString(GL_RENDERER));
    h = acache_fnv(h, (const char *)glGetString(GL_VERSION));
    s_aseed = h;
    snprintf(s_adir, sizeof s_adir, "%s/shaders", plat_data_dir());
    mkdir(s_adir, 0777);
    s_acache = 1;
    rt_log("GPU: shader cache on: %s", s_adir);
}

static uint64_t acache_key(const char *vs, const char *fs, int blit) {
    uint64_t h = s_aseed ^ (uint64_t)(blit ? 0x9E3779B1u : 0x85EBCA6Bu);
    h = acache_fnv(h, vs);
    return acache_fnv(h, fs);
}

static GLuint acache_load(uint64_t key) {
    char path[700];
    snprintf(path, sizeof path, "%s/%016llx.bin", s_adir, (unsigned long long)key);
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    uint32_t hdr[3];
    if (fread(hdr, 4, 3, f) != 3 || hdr[0] != 0x42535749u || hdr[2] < 64 || hdr[2] > (1u << 20)) {
        fclose(f);
        remove(path);
        return 0;
    }
    void *buf = malloc(hdr[2]);
    size_t got = buf ? fread(buf, 1, hdr[2], f) : 0;
    fclose(f);
    if (got != hdr[2]) {
        free(buf);
        remove(path);
        return 0;
    }
    GLuint p = glCreateProgram();
    s_putbin(p, (GLenum)hdr[1], buf, (GLint)hdr[2]);
    free(buf);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        glDeleteProgram(p);
        remove(path);
        return 0;
    }
    return p;
}

static void acache_save(GLuint p, uint64_t key) {
    GLint len = 0;
    glGetProgramiv(p, IW_PROGRAM_BINARY_LENGTH_OES, &len);
    if (len <= 64 || len > (1 << 20))
        return;
    void *buf = malloc((size_t)len);
    if (!buf)
        return;
    GLsizei got = 0;
    GLenum fmt = 0;
    s_getbin(p, len, &got, &fmt, buf);
    if (got > 64 && got <= len) {
        char path[700], tmp[720];
        snprintf(path, sizeof path, "%s/%016llx.bin", s_adir, (unsigned long long)key);
        snprintf(tmp, sizeof tmp, "%s.tmp", path);
        FILE *f = fopen(tmp, "wb");
        if (f) {
            uint32_t hdr[3] = {0x42535749u, (uint32_t)fmt, (uint32_t)got};
            int ok = fwrite(hdr, 4, 3, f) == 3 && fwrite(buf, 1, (size_t)got, f) == (size_t)got;
            ok = (fclose(f) == 0) && ok;
            if (ok)
                rename(tmp, path);
            else
                remove(tmp);
        }
    }
    free(buf);
}

static GLuint program_cached(const char *vs, const char *fs, int blit) {
    if (s_acache < 0)
        acache_init();
    if (!s_acache)
        return program_compile(vs, fs, blit);
    uint64_t key = acache_key(vs, fs, blit);
    uint64_t t0 = rt_now_us();
    GLuint p = acache_load(key);
    if (p) {
        s_ahit++;
        if (s_ahit <= 3 || s_ahit % 16 == 0)
            rt_log("GPU: program %016llx from the cache in %u ms (%u so far)", (unsigned long long)key,
                   (unsigned)((rt_now_us() - t0) / 1000u), s_ahit);
        return p;
    }
    p = program_compile(vs, fs, blit);
    s_amiss++;
    rt_log("GPU: program %016llx compiled in %u ms (%u compiled so far)", (unsigned long long)key,
           (unsigned)((rt_now_us() - t0) / 1000u), s_amiss);
    if (p)
        acache_save(p, key);
    return p;
}
#endif
