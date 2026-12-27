/* movie_android.inc - o tocador de video do port no Android, incluido em gpu/movie_gl.c no lugar do substituto de PC.
 * Toca as copias MP4 (H.264 + AAC) de <dados>/movies com o decodificador do aparelho (MediaCodec). Uma thread decodifica a imagem,
 * outra o som; a thread de desenho so envia o quadro pronto para a textura. Se o jogo parar de desenhar (menu, segundo plano) o
 * relogio do filme para junto. */
#include <aaudio/AAudio.h>
#include <fcntl.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "video/yuv.h"

typedef struct Player {
    char path[256];
    int loop;
    volatile int stop, failed, ended;
    volatile uint64_t beat_us;       /* a ultima vez que a thread de desenho passou */
    volatile int64_t clock_us;       /* tempo do filme */
    pthread_t vt, at;
    int has_vt, has_at;
    pthread_mutex_t mx;
    uint8_t *front, *back;           /* RGBA w x h */
    int w, h, fresh;
    uint32_t pts_ms;
} Player;

static Player *s_pl;
static int s_open, s_loop;
static GLuint s_tex;
static int s_tw, s_th;

static AMediaCodec *open_track(const char *path, const char *prefix, AMediaExtractor **ex_out, AMediaFormat **fmt_out) {
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return NULL;
    struct stat st;
    AMediaExtractor *ex = AMediaExtractor_new();
    AMediaCodec *codec = NULL;
    if (fstat(fd, &st) == 0 && AMediaExtractor_setDataSourceFd(ex, fd, 0, st.st_size) == AMEDIA_OK) {
        size_t n = AMediaExtractor_getTrackCount(ex);
        for (size_t i = 0; i < n && !codec; i++) {
            AMediaFormat *f = AMediaExtractor_getTrackFormat(ex, i);
            const char *mime = NULL;
            if (AMediaFormat_getString(f, AMEDIAFORMAT_KEY_MIME, &mime) && !strncmp(mime, prefix, strlen(prefix))) {
                codec = AMediaCodec_createDecoderByType(mime);
                if (codec && (AMediaCodec_configure(codec, f, NULL, NULL, 0) != AMEDIA_OK || AMediaCodec_start(codec) != AMEDIA_OK)) {
                    AMediaCodec_delete(codec);
                    codec = NULL;
                }
                if (codec) {
                    AMediaExtractor_selectTrack(ex, i);
                    *fmt_out = f;
                    continue;
                }
            }
            AMediaFormat_delete(f);
        }
    }
    close(fd);
    if (!codec) {
        AMediaExtractor_delete(ex);
        return NULL;
    }
    *ex_out = ex;
    return codec;
}

/* alimenta o decodificador com a proxima amostra; no fim do arquivo manda o fim (ou volta ao comeco) */
static void feed(Player *p, AMediaExtractor *ex, AMediaCodec *c, int *eos_sent) {
    if (*eos_sent)
        return;
    ssize_t in = AMediaCodec_dequeueInputBuffer(c, 2000);
    if (in < 0)
        return;
    size_t cap = 0;
    uint8_t *buf = AMediaCodec_getInputBuffer(c, (size_t)in, &cap);
    ssize_t n = buf ? AMediaExtractor_readSampleData(ex, buf, cap) : -1;
    if (n < 0) {
        AMediaCodec_queueInputBuffer(c, (size_t)in, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
        *eos_sent = 1;
        (void)p;
        return;
    }
    AMediaCodec_queueInputBuffer(c, (size_t)in, 0, (size_t)n, (uint64_t)AMediaExtractor_getSampleTime(ex), 0);
    AMediaExtractor_advance(ex);
}

static int drawing(Player *p) { return rt_now_us() - p->beat_us < 200000; }

static void *video_thread(void *arg) {
    Player *p = arg;
    AMediaExtractor *ex = NULL;
    AMediaFormat *tf = NULL;
    AMediaCodec *c = open_track(p->path, "video/", &ex, &tf);
    if (!c) {
        p->failed = 1;
        return NULL;
    }
    int32_t w = 0, h = 0;
    AMediaFormat_getInt32(tf, AMEDIAFORMAT_KEY_WIDTH, &w);
    AMediaFormat_getInt32(tf, AMEDIAFORMAT_KEY_HEIGHT, &h);
    AMediaFormat_delete(tf);
    int32_t stride = w, slice = h, color = 21, cl = 0, ct = 0;
    int eos_sent = 0;
    uint64_t last = rt_now_us();
    int64_t clock = 0;
    if (w <= 0 || h <= 0 || w > 2048 || h > 2048)
        p->failed = 1;
    while (!p->stop && !p->failed) {
        uint64_t now = rt_now_us();
        if (drawing(p))
            clock += (int64_t)(now - last);
        last = now;
        p->clock_us = clock;
        feed(p, ex, c, &eos_sent);
        AMediaCodecBufferInfo info;
        ssize_t out = AMediaCodec_dequeueOutputBuffer(c, &info, 4000);
        if (out == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
            AMediaFormat *f = AMediaCodec_getOutputFormat(c);
            int32_t v, r, b;
            AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_COLOR_FORMAT, &color);
            stride = w;
            slice = h;
            if (AMediaFormat_getInt32(f, "stride", &v) && v > 0) stride = v;
            if (AMediaFormat_getInt32(f, "slice-height", &v) && v > 0) slice = v;
            if (AMediaFormat_getInt32(f, "crop-left", &v) && AMediaFormat_getInt32(f, "crop-right", &r)) { cl = v; if (r - v + 1 > 0 && r - v + 1 < w) w = r - v + 1; }
            if (AMediaFormat_getInt32(f, "crop-top", &v) && AMediaFormat_getInt32(f, "crop-bottom", &b)) { ct = v; if (b - v + 1 > 0 && b - v + 1 < h) h = b - v + 1; }
            rt_log("movie: decodificador: %dx%d, cor %d, stride %d, slice %d", w, h, color, stride, slice);
            AMediaFormat_delete(f);
            continue;
        }
        if (out < 0)
            continue;
        /* espera a hora do quadro */
        while (!p->stop && info.presentationTimeUs > clock) {
            usleep(3000);
            now = rt_now_us();
            if (drawing(p))
                clock += (int64_t)(now - last);
            last = now;
            p->clock_us = clock;
        }
        size_t cap = 0;
        uint8_t *data = AMediaCodec_getOutputBuffer(c, (size_t)out, &cap);
        int planar = color == 19;
        if (data && info.size > 0 && (color == 19 || color == 21 || color == 0x7FA30C04)) {
            const uint8_t *base = data + info.offset;
            const uint8_t *y = base + (size_t)ct * stride + cl;
            const uint8_t *chroma = base + (size_t)stride * slice;
            int cstride = planar ? stride / 2 : stride, cstep = planar ? 1 : 2;
            const uint8_t *u = chroma + (size_t)(ct / 2) * cstride + (cl / 2) * cstep;
            const uint8_t *v = planar ? u + (size_t)cstride * (slice / 2) : u + 1;
            size_t need = (size_t)(v - base) + (size_t)((h - 1) / 2) * cstride + (size_t)((w - 1) / 2) * cstep + 1;
            if (need <= (size_t)info.size) {
                pthread_mutex_lock(&p->mx);
                if (!p->front || p->w != w || p->h != h) {
                    free(p->front);
                    free(p->back);
                    p->front = malloc((size_t)w * h * 4);
                    p->back = malloc((size_t)w * h * 4);
                    p->w = w;
                    p->h = h;
                }
                uint8_t *back = p->back;
                pthread_mutex_unlock(&p->mx);
                if (back) {
                    yuv_to_rgba(back, w, h, y, stride, u, v, cstride, cstep);
                    pthread_mutex_lock(&p->mx);
                    p->back = p->front;
                    p->front = back;
                    p->fresh = 1;
                    p->pts_ms = (uint32_t)(info.presentationTimeUs / 1000);
                    pthread_mutex_unlock(&p->mx);
                }
            } else {
                rt_log("movie: quadro menor que o esperado (%d bytes)", info.size);
                p->failed = 1;
            }
        } else if (info.size > 0) {
            rt_log("movie: formato de cor %d nao suportado", color);
            p->failed = 1;
        }
        AMediaCodec_releaseOutputBuffer(c, (size_t)out, 0);
        if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) {
            if (!p->loop) {
                p->ended = 1;
                break;
            }
            AMediaExtractor_seekTo(ex, 0, AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC);
            AMediaCodec_flush(c);
            eos_sent = 0;
            clock = 0;
        }
    }
    AMediaCodec_stop(c);
    AMediaCodec_delete(c);
    AMediaExtractor_delete(ex);
    return NULL;
}

static void *audio_thread(void *arg) {
    Player *p = arg;
    AMediaExtractor *ex = NULL;
    AMediaFormat *tf = NULL;
    AMediaCodec *c = open_track(p->path, "audio/", &ex, &tf);
    if (!c)
        return NULL;   /* filme sem som */
    int32_t rate = 48000, ch = 2;
    AMediaFormat_getInt32(tf, AMEDIAFORMAT_KEY_SAMPLE_RATE, &rate);
    AMediaFormat_getInt32(tf, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &ch);
    AMediaFormat_delete(tf);
    AAudioStreamBuilder *b = NULL;
    AAudioStream *st = NULL;
    if (AAudio_createStreamBuilder(&b) == AAUDIO_OK) {
        AAudioStreamBuilder_setSampleRate(b, rate);
        AAudioStreamBuilder_setChannelCount(b, ch);
        AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
        if (AAudioStreamBuilder_openStream(b, &st) != AAUDIO_OK)
            st = NULL;
        AAudioStreamBuilder_delete(b);
    }
    if (st)
        AAudioStream_requestStart(st);
    int eos_sent = 0;
    int16_t tmp[4096];
    while (!p->stop && st && ch > 0 && ch <= 8) {
        if (!drawing(p)) {
            usleep(10000);
            continue;
        }
        feed(p, ex, c, &eos_sent);
        AMediaCodecBufferInfo info;
        ssize_t out = AMediaCodec_dequeueOutputBuffer(c, &info, 4000);
        if (out < 0)
            continue;
        size_t cap = 0;
        uint8_t *data = AMediaCodec_getOutputBuffer(c, (size_t)out, &cap);
        if (data && info.size > 0) {
            const int16_t *pcm = (const int16_t *)(data + info.offset);
            size_t left = (size_t)info.size / 2;
            while (left >= (size_t)ch && !p->stop) {
                size_t n = left < 4096 ? left : 4096;
                n -= n % ch;
                int vol = g_movie.volume;
                if (vol < 0) vol = 0;
                if (vol > 32768) vol = 32768;
                for (size_t i = 0; i < n; i++)
                    tmp[i] = (int16_t)((pcm[i] * vol) >> 15);
                if (AAudioStream_write(st, tmp, (int32_t)(n / ch), 100000000LL) <= 0)
                    break;
                pcm += n;
                left -= n;
            }
        }
        AMediaCodec_releaseOutputBuffer(c, (size_t)out, 0);
        if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) {
            if (!p->loop)
                break;
            AMediaExtractor_seekTo(ex, 0, AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC);
            AMediaCodec_flush(c);
            eos_sent = 0;
        }
    }
    if (st) {
        AAudioStream_requestStop(st);
        AAudioStream_close(st);
    }
    AMediaCodec_stop(c);
    AMediaCodec_delete(c);
    AMediaExtractor_delete(ex);
    return NULL;
}

static void player_close(void) {
    Player *p = s_pl;
    s_pl = NULL;
    s_open = 0;
    g_movie.have_frame = 0;
    if (!p)
        return;
    p->stop = 1;
    if (p->has_vt) pthread_join(p->vt, NULL);
    if (p->has_at) pthread_join(p->at, NULL);
    pthread_mutex_destroy(&p->mx);
    free(p->front);
    free(p->back);
    free(p);
}

static int player_open(const char *path, int loop) {
    if (access(path, R_OK) != 0 || strlen(path) >= sizeof ((Player *)0)->path)
        return -1;
    Player *p = calloc(1, sizeof *p);
    if (!p)
        return -1;
    strcpy(p->path, path);
    p->loop = loop;
    p->beat_us = rt_now_us();
    pthread_mutex_init(&p->mx, NULL);
    p->has_vt = pthread_create(&p->vt, NULL, video_thread, p) == 0;
    if (!p->has_vt) {
        free(p);
        return -1;
    }
    p->has_at = pthread_create(&p->at, NULL, audio_thread, p) == 0;
    s_pl = p;
    s_open = 1;
    s_loop = loop;
    s_tw = s_th = 0;
    rt_log("movie: %s: tocando com o decodificador do aparelho", path);
    return 0;
}

void movie_render_begin(void) {
    Player *p = s_pl;
    if (!s_open || !p)
        return;
    p->beat_us = rt_now_us();
    if (p->failed) {
        g_movie.state = MV_FAILED;
        return;
    }
    pthread_mutex_lock(&p->mx);
    if (p->fresh && p->front) {
        if (!s_tex) {
            glGenTextures(1, &s_tex);
            glBindTexture(GL_TEXTURE_2D, s_tex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        glBindTexture(GL_TEXTURE_2D, s_tex);
        if (s_tw != p->w || s_th != p->h) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, p->w, p->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p->front);
            s_tw = p->w;
            s_th = p->h;
        } else
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, p->w, p->h, GL_RGBA, GL_UNSIGNED_BYTE, p->front);
        p->fresh = 0;
        g_movie.have_frame = 1;
        g_movie.state = MV_PLAYING;
    }
    g_movie.time_ms = p->pts_ms;
    pthread_mutex_unlock(&p->mx);
    if (p->ended) {
        if (g_movie.state != MV_ENDED)
            rt_log("movie: fim");
        g_movie.state = MV_ENDED;
    }
}

unsigned movie_gl_texture(void) { return s_open && g_movie.have_frame ? s_tex : 0; }
