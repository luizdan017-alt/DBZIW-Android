/* vkgl.c - as chamadas OpenGL ES que o gs_gles.c usa, implementadas sobre o Vulkan (vkcore).
 *
 * Por que assim: o replay do GS (draw_list, alvos, estado, deflicker, DATE...) tem centenas de regras ajustadas ao jogo; esta camada as deixa
 * como estao (o mesmo gs_gles.c e compilado contra ela, com vkgl_rename.h) e concentra aqui, num so lugar testavel, o que muda de API.
 *
 * O que muda do GL para o Vulkan, e como e tratado:
 *  - Os comandos vao para dois buffers de comandos por submissao: "xfer" (envios de textura, copias, mipmaps: roda primeiro) e "draw" (passes de
 *    render). Um envio nunca interrompe um passe: se a textura ja foi usada por um desenho desta submissao, ela ganha uma nova imagem (versao),
 *    como os drivers de GPUs de blocos fazem. Escrever pixels da CPU numa textura que e alvo de render e feito por um desenho (copia), no
 *    proprio passe do alvo, para manter a ordem do GL.
 *  - Um passe de render comeca no primeiro desenho (ou limpeza com desenhos antes); glClear antes dele vira a operacao de carga do passe.
 *    Alvos terminam cada passe em SHADER_READ_ONLY: amostrar um alvo em outro passe nao exige transicao.
 *  - Buffers de vertices/indices: o GL os orfana (glBufferData) ou reescreve (glBufferSubData); aqui cada um aponta para uma regiao de um
 *    anel de paginas visiveis ao host, que so volta ao uso depois que a GPU termina a submissao. SubData sobre bytes que um desenho ja leu
 *    nesta submissao copia a regiao antes (copy-on-write).
 *  - Uniforms: cada programa guarda os valores; no desenho, se mudaram, vao para um bloco de 512 bytes do anel (offset dinamico).
 *  - Shaders: o texto GLSL que o jogo envia e identificado pelo hash do corpo (gs_glsl_ids.h) e os #define do prefixo viram constantes de
 *    especializacao do SPIR-V pre-compilado (gs_spv.h). Shader desconhecido: o link falha e vkgl_failed() fica 1 (o jogo volta ao OpenGL).
 */
#include "vkgl_rename.h"
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gs_glsl_ids.h"
#include "gs_slots.h"
#include "gs_spv.h"
#include "vkgl.h"

#define NSUB 3
#define PAGE_BYTES (8u << 20)
#define UBO_BYTES (VKGS_NSLOTS * 16u)
#define NSAMP 24
#define MAXATTR 5

typedef struct Img Img;
struct Img {
    VkImage im;
    VkDeviceMemory mem;
    VkImageView view;
    uint32_t w, h, levels;
    VkFormat fmt;
    VkImageLayout layout;     /* o layout ao fim de tudo que ja foi gravado, na ordem de execucao (xfer, depois draw) */
    VkImageAspectFlags aspect;
    uint64_t used;            /* a submissao (serial) do ultimo desenho que a amostrou ou usou como alvo */
    int blk;                  /* bloco de memoria (subalocacao), ou -1: alocacao so dela */
    VkDeviceSize off, asize;
    VkDescriptorSet dset[NSAMP];
    VkDescriptorPool dpool[NSAMP];
};

typedef struct Page Page;
struct Page {
    VkcBuffer b;
    size_t used;
    Page *next;
    VkDescriptorSet ubo_set;
};
typedef struct { VkBuffer buf; VkDeviceSize off; uint8_t *ptr; Page *pg; size_t size; } Reg;

typedef struct Defer Defer;
struct Defer { Img *img; VkFramebuffer fb; Defer *next; };

typedef struct {
    VkCommandBuffer cb[2];    /* 0: xfer, 1: draw */
    int open[2];
    VkFence fence;
    int pending;
    uint64_t serial;
    Page *pages;
    Defer *defer;
} Sub;

typedef struct { size_t a, b; } Range;
typedef struct { Reg r; size_t size; Range used[8]; int nused; int alive; } Buf;

typedef struct { GLenum minf, magf, ws, wt; } SampKey;
typedef struct { int alive; Img *img; GLenum minf, magf, ws, wt; int attached; } Tex;
typedef struct { int alive; Img *img; GLenum fmt; int w, h; } Rb;
typedef struct { int alive; GLuint color, depth; VkFramebuffer fb; Img *fbc, *fbd; } Fbo;

typedef struct {
    int kind[2];              /* VS e FS (VKGL_*) */
    int ok, linked;
    GLuint vs_sh, fs_sh;
    uint32_t vspec[8], fspec[12];   /* dados das constantes de especializacao */
    float s[VKGS_NSLOTS][4];  /* os uniforms */
    int alive;
} Prog;

typedef struct { int alive; GLenum type; char *src; } Shader;

typedef struct { int en; GLuint buf; GLint size; GLenum type; int norm; GLsizei stride; size_t ptr; } Attr;

/* ---------------------------------------------------------------- estado global */
static VkcCtx *C;
static int g_failed;
static char g_err[256];
static uint64_t g_serial = 1;
static Sub g_sub[NSUB];
static int g_cur;
static Page *g_free_pages;
static VkDescriptorSetLayout g_dsl_tex, g_dsl_ubo;
static VkPipelineLayout g_layout;
static VkSampler g_samp[NSAMP];
static SampKey g_sampk[NSAMP];
static int g_nsamp;
static unsigned g_stat_pipes, g_stat_submits, g_stat_passes;
static VkFormat g_depth_fmt;
static VkImageAspectFlags g_depth_aspect;

/* GL */
static GLenum g_glerr;
static Tex *g_tex; static GLuint g_ntex;
static Rb *g_rb; static GLuint g_nrb;
static Fbo *g_fbo; static GLuint g_nfbo;
static Buf *g_buf; static GLuint g_nbuf;
static Prog *g_prog; static GLuint g_nprog;
static Shader *g_sh; static GLuint g_nsh;
static GLuint b_tex, b_fbo, b_rb, b_arr, b_elem, b_prog;
static Attr g_attr[8];
static int g_vp[4], g_sc[4], g_sc_on;
static int g_blend_on, g_depth_on, g_cull_on, g_dmask = 1;
static GLenum g_beq[2] = {GL_FUNC_ADD, GL_FUNC_ADD}, g_bf[4] = {GL_ONE, GL_ZERO, GL_ONE, GL_ZERO};
static GLenum g_dfunc = GL_LESS, g_cullface = GL_BACK, g_front = GL_CCW;
static int g_cmask = 15;
static float g_clearc[4], g_cleard = 1.0f;
static int g_zto;
static Img *g_default_fb;   /* o framebuffer padrao: imagem fora da tela */
static int g_screen_w, g_screen_h;
static Img *g_white;        /* textura 1x1 branca para conjuntos de descritores sem textura */
static Reg g_zero_attr;     /* (0,0,0,1) para atributos desligados */

/* passe aberto */
static struct {
    int active;
    int target;               /* 0: padrao; senao o FBO */
    Img *color, *depth;
    int w, h;
    int draws;
    /* limpeza pendente (antes do passe abrir) */
    int pend_color, pend_depth;
    float pc[4], pd;
    VkRenderPass rp;
    VkPipeline bound_pipe;
    int vp_set;
} P;

static void fail(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    if (!g_failed) vsnprintf(g_err, sizeof g_err, fmt, ap);
    va_end(ap);
    g_failed = 1;
    if (C && C->log) C->log(C->log_user, g_err);
}
const char *vkgl_last_error(void) { return g_err; }
int vkgl_failed(void) { return g_failed; }
void vkgl_stats(unsigned *a, unsigned *b, unsigned *c) { if (a) *a = g_stat_pipes; if (b) *b = g_stat_submits; if (c) *c = g_stat_passes; }
static void glerror(GLenum e) { if (!g_glerr) g_glerr = e; }

static uint32_t mem_type(uint32_t bits, VkMemoryPropertyFlags want) {
    for (uint32_t i = 0; i < C->mem.memoryTypeCount; i++)
        if ((bits & (1u << i)) && (C->mem.memoryTypes[i].propertyFlags & want) == want) return i;
    return UINT32_MAX;
}

/* ---------------------------------------------------------------- submissoes e comandos */
static Sub *sub(void) { return &g_sub[g_cur]; }

static VkCommandBuffer cb_get(int which) {
    Sub *s = sub();
    if (!s->open[which]) {
        VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, NULL};
        C->f.vkResetCommandBuffer(s->cb[which], 0);
        C->f.vkBeginCommandBuffer(s->cb[which], &bi);
        s->open[which] = 1;
        /* tudo que as submissoes anteriores (e, no draw, o xfer) escreveram fica visivel antes de comecar */
        VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
        C->f.vkCmdPipelineBarrier(s->cb[which], VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    }
    return s->cb[which];
}

/* Memoria das imagens: o Vulkan so garante 4096 alocacoes ao mesmo tempo e o jogo guarda milhares de texturas, entao as pequenas
   dividem blocos grandes (lista de trechos livres por bloco, ordenada, juntando os vizinhos); as grandes tem alocacao propria. */
static VkPipelineCache g_pcache;
static char g_pcache_path[600];
static unsigned g_pcache_saved;
#define IMG_BLOCK (32u << 20)
#define MAX_BLOCKS 96
typedef struct { VkDeviceSize off, size; } Span;
typedef struct { VkDeviceMemory mem; uint32_t type; Span *f; int n, cap; } Block;
static Block g_blk[MAX_BLOCKS];
static int g_nblk;
static unsigned g_allocs, g_allocs_peak;

static int span_insert(Block *b, int at, VkDeviceSize off, VkDeviceSize size) {
    if (b->n == b->cap) {
        int nc = b->cap ? b->cap * 2 : 64;
        Span *nf = realloc(b->f, (size_t)nc * sizeof *nf);
        if (!nf) return -1;   /* o trecho fica perdido ate o fim do processo; nada quebra */
        b->f = nf;
        b->cap = nc;
    }
    memmove(b->f + at + 1, b->f + at, (size_t)(b->n - at) * sizeof *b->f);
    b->f[at] = (Span){off, size};
    b->n++;
    return 0;
}
static void span_remove(Block *b, int at) {
    memmove(b->f + at, b->f + at + 1, (size_t)(b->n - at - 1) * sizeof *b->f);
    b->n--;
}
static int block_take(Block *b, VkDeviceSize size, VkDeviceSize align, VkDeviceSize *out) {
    for (int i = 0; i < b->n; i++) {
        VkDeviceSize o = b->f[i].off, e = o + b->f[i].size, a = (o + align - 1) / align * align;
        if (a + size > e) continue;
        span_remove(b, i);
        if (e > a + size) span_insert(b, i, a + size, e - (a + size));
        if (a > o) span_insert(b, i, o, a - o);
        *out = a;
        return 1;
    }
    return 0;
}
static void block_give(Block *b, VkDeviceSize off, VkDeviceSize size) {
    int i = 0;
    while (i < b->n && b->f[i].off < off) i++;
    if (span_insert(b, i, off, size) != 0) return;
    if (i + 1 < b->n && b->f[i].off + b->f[i].size == b->f[i + 1].off) { b->f[i].size += b->f[i + 1].size; span_remove(b, i + 1); }
    if (i > 0 && b->f[i - 1].off + b->f[i - 1].size == b->f[i].off) { b->f[i - 1].size += b->f[i].size; span_remove(b, i); }
}
static VkDeviceMemory mem_new(VkDeviceSize size, uint32_t type) {
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, size, type};
    VkDeviceMemory m = VK_NULL_HANDLE;
    if (C->f.vkAllocateMemory(C->dev, &ai, NULL, &m) != VK_SUCCESS) return VK_NULL_HANDLE;
    if (++g_allocs > g_allocs_peak) g_allocs_peak = g_allocs;
    return m;
}
static int img_mem(Img *im, const VkMemoryRequirements *mr) {
    uint32_t type = mem_type(mr->memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (type == UINT32_MAX) return -1;
    im->asize = mr->size;
    if (mr->size <= IMG_BLOCK / 4) {
        VkDeviceSize off;
        for (int i = 0; i < g_nblk; i++)
            if (g_blk[i].type == type && block_take(&g_blk[i], mr->size, mr->alignment, &off)) { im->blk = i; im->off = off; im->mem = g_blk[i].mem; return 0; }
        if (g_nblk < MAX_BLOCKS) {
            Block *b = &g_blk[g_nblk];
            memset(b, 0, sizeof *b);
            b->type = type;
            b->mem = mem_new(IMG_BLOCK, type);
            if (b->mem && span_insert(b, 0, 0, IMG_BLOCK) == 0 && block_take(b, mr->size, mr->alignment, &off)) { im->blk = g_nblk++; im->off = off; im->mem = b->mem; return 0; }
            if (b->mem) { C->f.vkFreeMemory(C->dev, b->mem, NULL); g_allocs--; }
        }
    }
    im->blk = -1;
    im->off = 0;
    im->mem = mem_new(mr->size, type);
    return im->mem ? 0 : -1;
}
unsigned vkgl_alloc_peak(void) { return g_allocs_peak; }

static void img_destroy(Img *im) {
    if (!im) return;
    for (int i = 0; i < NSAMP; i++)
        if (im->dset[i]) C->f.vkFreeDescriptorSets(C->dev, im->dpool[i], 1, &im->dset[i]);
    if (im->view) C->f.vkDestroyImageView(C->dev, im->view, NULL);
    if (im->im) C->f.vkDestroyImage(C->dev, im->im, NULL);
    if (im->mem && im->blk < 0) { C->f.vkFreeMemory(C->dev, im->mem, NULL); g_allocs--; }
    else if (im->mem) block_give(&g_blk[im->blk], im->off, im->asize);
    free(im);
}

static void defer_img(Img *im) {
    if (!im || im == g_default_fb || im == g_white) return;
    Defer *d = calloc(1, sizeof *d);
    d->img = im;
    d->next = sub()->defer;
    sub()->defer = d;
}
static void defer_fb(VkFramebuffer fb) {
    if (!fb) return;
    Defer *d = calloc(1, sizeof *d);
    d->fb = fb;
    d->next = sub()->defer;
    sub()->defer = d;
}

static void sub_retire(Sub *s) {
    for (Defer *d = s->defer; d;) {
        Defer *n = d->next;
        if (d->img) img_destroy(d->img);
        if (d->fb) C->f.vkDestroyFramebuffer(C->dev, d->fb, NULL);
        free(d);
        d = n;
    }
    s->defer = NULL;
    while (s->pages) {
        Page *p = s->pages;
        s->pages = p->next;
        p->used = 0;
        p->next = g_free_pages;
        g_free_pages = p;
    }
    s->pending = 0;
}

static void sub_wait(Sub *s) {
    if (s->pending) {
        C->f.vkWaitForFences(C->dev, 1, &s->fence, VK_TRUE, UINT64_MAX);
        C->f.vkResetFences(C->dev, 1, &s->fence);
        sub_retire(s);
    }
}

static Page *page_new(size_t bytes) {
    Page *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    if (vkc_buffer_create(C, &p->b, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, 1) != 0) {
        free(p);
        return NULL;
    }
    return p;
}

static Reg reg_alloc(size_t bytes, size_t align) {
    Reg r;
    memset(&r, 0, sizeof r);
    Sub *s = sub();
    if (align < 16) align = 16;
    Page *pg = s->pages;
    size_t off = pg ? (pg->used + align - 1) & ~(align - 1) : 0;
    if (!pg || off + bytes > pg->b.size) {
        Page *n = NULL;
        size_t need = bytes + align;
        /* pedido comum: uma pagina do tamanho padrao; pedido grande: a menor pagina livre em que caiba (senao cada envio grande criava
           uma pagina nova que nunca mais era usada) */
        Page **best = NULL;
        for (Page **pp = &g_free_pages; *pp; pp = &(*pp)->next) {
            size_t sz = (size_t)(*pp)->b.size;
            if (need <= PAGE_BYTES ? sz != PAGE_BYTES : sz < need) continue;
            if (!best || sz < (size_t)(*best)->b.size) best = pp;
            if (need <= PAGE_BYTES) break;
        }
        if (best) { n = *best; *best = n->next; }
        else n = page_new(need <= PAGE_BYTES ? PAGE_BYTES : (need + (1u << 20) - 1) & ~(size_t)((1u << 20) - 1));
        if (!n) { fail("sem memoria para o anel de envio (%zu bytes)", bytes); return r; }
        n->used = 0;
        n->next = s->pages;
        s->pages = n;
        pg = n;
        off = 0;
    }
    pg->used = off + bytes;
    r.buf = pg->b.buf;
    r.off = off;
    r.ptr = (uint8_t *)pg->b.map + off;
    r.pg = pg;
    r.size = bytes;
    return r;
}

/* o conjunto de descritores do bloco de uniforms de uma pagina (criado quando preciso) */
static VkDescriptorPool g_ubo_pool;
static VkDescriptorSet page_ubo_set(Page *pg) {
    if (pg->ubo_set) return pg->ubo_set;
    if (!g_ubo_pool) {
        VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 256};
        VkDescriptorPoolCreateInfo pi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, 0, 256, 1, &ps};
        if (C->f.vkCreateDescriptorPool(C->dev, &pi, NULL, &g_ubo_pool) != VK_SUCCESS) { fail("pool de uniforms"); return VK_NULL_HANDLE; }
    }
    VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, g_ubo_pool, 1, &g_dsl_ubo};
    if (C->f.vkAllocateDescriptorSets(C->dev, &ai, &pg->ubo_set) != VK_SUCCESS) { fail("conjunto de uniforms"); return VK_NULL_HANDLE; }
    VkDescriptorBufferInfo bi = {pg->b.buf, 0, UBO_BYTES};
    VkWriteDescriptorSet w;
    memset(&w, 0, sizeof w);
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet = pg->ubo_set;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    w.pBufferInfo = &bi;
    C->f.vkUpdateDescriptorSets(C->dev, 1, &w, 0, NULL);
    return pg->ubo_set;
}

static void pass_end(void);

static VkSemaphore g_wait_sem, g_signal_sem;   /* so para a submissao que leva o quadro ao swapchain */

/* envia o que foi gravado e passa para a proxima submissao */
static void submit(int wait) {
    pass_end();
    Sub *s = sub();
    VkCommandBuffer cbs[2];
    int n = 0;
    for (int i = 0; i < 2; i++) {
        if (s->open[i]) {
            C->f.vkEndCommandBuffer(s->cb[i]);
            s->open[i] = 0;
            cbs[n++] = s->cb[i];
        }
    }
    if (!n) {
        if (wait) { /* nada gravado: so espera o que ainda voa */ for (int i = 0; i < NSUB; i++) sub_wait(&g_sub[i]); }
        return;
    }
    VkSubmitInfo si;
    memset(&si, 0, sizeof si);
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = n;
    si.pCommandBuffers = cbs;
    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    if (g_wait_sem) { si.waitSemaphoreCount = 1; si.pWaitSemaphores = &g_wait_sem; si.pWaitDstStageMask = &wait_stage; }
    if (g_signal_sem) { si.signalSemaphoreCount = 1; si.pSignalSemaphores = &g_signal_sem; }
    if (C->f.vkQueueSubmit(C->queue, 1, &si, s->fence) != VK_SUCCESS) { fail("vkQueueSubmit falhou"); return; }
    s->pending = 1;
    g_stat_submits++;
    g_serial++;
    g_cur = (g_cur + 1) % NSUB;
    sub_wait(sub());   /* a submissao que vai ser reusada precisa ter terminado */
    if (wait) for (int i = 0; i < NSUB; i++) sub_wait(&g_sub[i]);
}

/* ---------------------------------------------------------------- imagens */
static Img *img_new(uint32_t w, uint32_t h, uint32_t levels, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect) {
    Img *im = calloc(1, sizeof *im);
    if (!im) return NULL;
    im->w = w; im->h = h; im->levels = levels; im->fmt = fmt; im->aspect = aspect; im->layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageCreateInfo ii;
    memset(&ii, 0, sizeof ii);
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = fmt;
    ii.extent = (VkExtent3D){w, h, 1};
    ii.mipLevels = levels;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = usage;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (C->f.vkCreateImage(C->dev, &ii, NULL, &im->im) != VK_SUCCESS) { fail("vkCreateImage %ux%u", w, h); free(im); return NULL; }
    VkMemoryRequirements mr;
    C->f.vkGetImageMemoryRequirements(C->dev, im->im, &mr);
    if (img_mem(im, &mr) != 0) { fail("memoria de imagem %ux%u", w, h); img_destroy(im); return NULL; }
    C->f.vkBindImageMemory(C->dev, im->im, im->mem, im->off);
    VkImageViewCreateInfo vi;
    memset(&vi, 0, sizeof vi);
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = im->im;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = fmt;
    vi.subresourceRange = (VkImageSubresourceRange){aspect, 0, levels, 0, 1};
    if (C->f.vkCreateImageView(C->dev, &vi, NULL, &im->view) != VK_SUCCESS) { fail("vkCreateImageView"); img_destroy(im); return NULL; }
    return im;
}

static void img_barrier(VkCommandBuffer cb, Img *im, VkImageLayout to, VkPipelineStageFlags ss, VkAccessFlags sa, VkPipelineStageFlags ds, VkAccessFlags da) {
    VkImageMemoryBarrier b;
    memset(&b, 0, sizeof b);
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = sa;
    b.dstAccessMask = da;
    b.oldLayout = im->layout;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = im->im;
    b.subresourceRange = (VkImageSubresourceRange){im->aspect, 0, im->levels, 0, 1};
    C->f.vkCmdPipelineBarrier(cb, ss, ds, 0, 0, NULL, 0, NULL, 1, &b);
    im->layout = to;
}

/* garante o layout (no xfer): para uso fora de passes */
static void img_to(VkCommandBuffer cb, Img *im, VkImageLayout to) {
    if (im->layout == to) return;
    VkAccessFlags sa = 0, da = 0;
    switch (im->layout) {
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL: sa = VK_ACCESS_TRANSFER_WRITE_BIT; break;
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL: sa = VK_ACCESS_TRANSFER_READ_BIT; break;
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL: sa = VK_ACCESS_SHADER_READ_BIT; break;
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL: sa = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; break;
    case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL: sa = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT; break;
    default: break;
    }
    switch (to) {
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL: da = VK_ACCESS_TRANSFER_WRITE_BIT; break;
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL: da = VK_ACCESS_TRANSFER_READ_BIT; break;
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL: da = VK_ACCESS_SHADER_READ_BIT; break;
    case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL: da = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT; break;
    default: da = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT; break;
    }
    img_barrier(cb, im, to, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, sa | VK_ACCESS_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, da | VK_ACCESS_MEMORY_READ_BIT);
}

#define TEX_USAGE (VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)

/* escreve w x h pixels RGBA (linhas seguidas) em (x, y) do nivel 0 de im, no xfer */
static void img_upload(Img *im, int x, int y, int w, int h, const void *px) {
    Reg r = reg_alloc((size_t)w * h * 4, 4);
    if (!r.ptr) return;
    memcpy(r.ptr, px, (size_t)w * h * 4);
    VkCommandBuffer cb = cb_get(0);
    img_to(cb, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy rg;
    memset(&rg, 0, sizeof rg);
    rg.bufferOffset = r.off;
    rg.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    rg.imageOffset = (VkOffset3D){x, y, 0};
    rg.imageExtent = (VkExtent3D){(uint32_t)w, (uint32_t)h, 1};
    C->f.vkCmdCopyBufferToImage(cb, r.buf, im->im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
    img_to(cb, im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

/* ---------------------------------------------------------------- amostradores e descritores de textura */
static GLenum norm_min(GLenum f) { return f; }
static int samp_index(GLenum minf, GLenum magf, GLenum ws, GLenum wt) {
    for (int i = 0; i < g_nsamp; i++)
        if (g_sampk[i].minf == minf && g_sampk[i].magf == magf && g_sampk[i].ws == ws && g_sampk[i].wt == wt) return i;
    if (g_nsamp == NSAMP) { fail("amostradores demais"); return 0; }
    VkSamplerCreateInfo si;
    memset(&si, 0, sizeof si);
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = magf == GL_NEAREST ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    si.minFilter = (norm_min(minf) == GL_NEAREST || minf == GL_NEAREST_MIPMAP_NEAREST || minf == GL_NEAREST_MIPMAP_LINEAR) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    si.mipmapMode = (minf == GL_NEAREST_MIPMAP_LINEAR || minf == GL_LINEAR_MIPMAP_LINEAR) ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = ws == GL_REPEAT ? VK_SAMPLER_ADDRESS_MODE_REPEAT : ws == GL_MIRRORED_REPEAT ? VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeV = wt == GL_REPEAT ? VK_SAMPLER_ADDRESS_MODE_REPEAT : wt == GL_MIRRORED_REPEAT ? VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.maxLod = 16.0f;
    if (C->f.vkCreateSampler(C->dev, &si, NULL, &g_samp[g_nsamp]) != VK_SUCCESS) { fail("vkCreateSampler"); return 0; }
    g_sampk[g_nsamp] = (SampKey){minf, magf, ws, wt};
    return g_nsamp++;
}

#define MAX_DPOOLS 64
static VkDescriptorPool g_dpools[MAX_DPOOLS];
static int g_ndpools;
static VkDescriptorSet dset_alloc(VkDescriptorPool *used_pool) {
    for (int attempt = 0; attempt < 2; attempt++) {
        if (g_ndpools) {
            VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, g_dpools[g_ndpools - 1], 1, &g_dsl_tex};
            VkDescriptorSet s;
            if (C->f.vkAllocateDescriptorSets(C->dev, &ai, &s) == VK_SUCCESS) { *used_pool = g_dpools[g_ndpools - 1]; return s; }
        }
        if (g_ndpools == MAX_DPOOLS) break;
        VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1024};
        VkDescriptorPoolCreateInfo pi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT, 1024, 1, &ps};
        if (C->f.vkCreateDescriptorPool(C->dev, &pi, NULL, &g_dpools[g_ndpools]) != VK_SUCCESS) break;
        g_ndpools++;
    }
    fail("sem conjuntos de descritores de textura");
    return VK_NULL_HANDLE;
}

static VkDescriptorSet img_dset(Img *im, int si) {
    if (im->dset[si]) return im->dset[si];
    VkDescriptorSet s = dset_alloc(&im->dpool[si]);
    if (!s) return VK_NULL_HANDLE;
    VkDescriptorImageInfo ii = {g_samp[si], im->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet w;
    memset(&w, 0, sizeof w);
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet = s;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &ii;
    C->f.vkUpdateDescriptorSets(C->dev, 1, &w, 0, NULL);
    im->dset[si] = s;
    return s;
}

/* ---------------------------------------------------------------- tabelas de objetos GL */
#define GROW(arr, n, want, T)                                                         \
    do {                                                                              \
        if ((want) >= (n)) {                                                          \
            GLuint nn = (n) ? (n) * 2 : 64;                                           \
            while (nn <= (want)) nn *= 2;                                             \
            T *na = realloc(arr, nn * sizeof(T));                                     \
            if (!na) { fail("sem memoria"); return 0; }                               \
            memset(na + (n), 0, (nn - (n)) * sizeof(T));                              \
            arr = na;                                                                 \
            n = nn;                                                                   \
        }                                                                             \
    } while (0)

static GLuint tex_new(void) {
    for (GLuint i = 1; i < g_ntex; i++) if (!g_tex[i].alive) { memset(&g_tex[i], 0, sizeof g_tex[i]); g_tex[i].alive = 1; g_tex[i].minf = GL_NEAREST_MIPMAP_LINEAR; g_tex[i].magf = GL_LINEAR; g_tex[i].ws = g_tex[i].wt = GL_REPEAT; return i; }
    GLuint i = g_ntex ? g_ntex : 1;
    GROW(g_tex, g_ntex, i, Tex);
    g_tex[i].alive = 1; g_tex[i].minf = GL_NEAREST_MIPMAP_LINEAR; g_tex[i].magf = GL_LINEAR; g_tex[i].ws = g_tex[i].wt = GL_REPEAT;
    return i;
}
static GLuint rb_new(void) {
    for (GLuint i = 1; i < g_nrb; i++) if (!g_rb[i].alive) { memset(&g_rb[i], 0, sizeof g_rb[i]); g_rb[i].alive = 1; return i; }
    GLuint i = g_nrb ? g_nrb : 1;
    GROW(g_rb, g_nrb, i, Rb);
    g_rb[i].alive = 1;
    return i;
}
static GLuint fbo_new(void) {
    for (GLuint i = 1; i < g_nfbo; i++) if (!g_fbo[i].alive) { memset(&g_fbo[i], 0, sizeof g_fbo[i]); g_fbo[i].alive = 1; return i; }
    GLuint i = g_nfbo ? g_nfbo : 1;
    GROW(g_fbo, g_nfbo, i, Fbo);
    g_fbo[i].alive = 1;
    return i;
}
static GLuint buf_new(void) {
    for (GLuint i = 1; i < g_nbuf; i++) if (!g_buf[i].alive) { memset(&g_buf[i], 0, sizeof g_buf[i]); g_buf[i].alive = 1; return i; }
    GLuint i = g_nbuf ? g_nbuf : 1;
    GROW(g_buf, g_nbuf, i, Buf);
    g_buf[i].alive = 1;
    return i;
}
static GLuint prog_new(void) {
    for (GLuint i = 1; i < g_nprog; i++) if (!g_prog[i].alive) { memset(&g_prog[i], 0, sizeof g_prog[i]); g_prog[i].alive = 1; return i; }
    GLuint i = g_nprog ? g_nprog : 1;
    GROW(g_prog, g_nprog, i, Prog);
    g_prog[i].alive = 1;
    return i;
}
static GLuint sh_new(void) {
    for (GLuint i = 1; i < g_nsh; i++) if (!g_sh[i].alive) { memset(&g_sh[i], 0, sizeof g_sh[i]); g_sh[i].alive = 1; return i; }
    GLuint i = g_nsh ? g_nsh : 1;
    GROW(g_sh, g_nsh, i, Shader);
    g_sh[i].alive = 1;
    return i;
}
static Tex *tex_of(GLuint id) { return id && id < g_ntex && g_tex[id].alive ? &g_tex[id] : NULL; }
static Rb *rb_of(GLuint id) { return id && id < g_nrb && g_rb[id].alive ? &g_rb[id] : NULL; }
static Fbo *fbo_of(GLuint id) { return id && id < g_nfbo && g_fbo[id].alive ? &g_fbo[id] : NULL; }
static Buf *buf_of(GLuint id) { return id && id < g_nbuf && g_buf[id].alive ? &g_buf[id] : NULL; }
static Prog *prog_of(GLuint id) { return id && id < g_nprog && g_prog[id].alive ? &g_prog[id] : NULL; }

/* ---------------------------------------------------------------- passes de render */
typedef struct { VkRenderPass rp; int depth, cop, dop; } RpEnt;
static RpEnt g_rps[24];
static int g_nrps;

static VkRenderPass get_rp(int depth, int cop, int dop) {   /* cop, dop: 0 carregar, 1 limpar, 2 nao importa */
    for (int i = 0; i < g_nrps; i++)
        if (g_rps[i].depth == depth && g_rps[i].cop == cop && g_rps[i].dop == dop) return g_rps[i].rp;
    VkAttachmentDescription at[2];
    memset(at, 0, sizeof at);
    at[0].format = VK_FORMAT_R8G8B8A8_UNORM;
    at[0].samples = VK_SAMPLE_COUNT_1_BIT;
    at[0].loadOp = cop == 0 ? VK_ATTACHMENT_LOAD_OP_LOAD : cop == 1 ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    at[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    at[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; at[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    at[0].initialLayout = cop == 0 ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
    at[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    at[1].format = g_depth_fmt;
    at[1].samples = VK_SAMPLE_COUNT_1_BIT;
    at[1].loadOp = dop == 0 ? VK_ATTACHMENT_LOAD_OP_LOAD : dop == 1 ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    at[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    at[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; at[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    at[1].initialLayout = dop == 0 ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
    at[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkAttachmentReference cr = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}, dr = {1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sp;
    memset(&sp, 0, sizeof sp);
    sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sp.colorAttachmentCount = 1;
    sp.pColorAttachments = &cr;
    sp.pDepthStencilAttachment = depth ? &dr : NULL;
    VkSubpassDependency dep[2];
    memset(dep, 0, sizeof dep);
    dep[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dep[0].dstSubpass = 0;
    dep[0].srcStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    dep[0].dstStageMask = VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT;
    dep[0].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    dep[0].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    dep[1].srcSubpass = 0;
    dep[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dep[1].srcStageMask = VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT;
    dep[1].dstStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    dep[1].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    dep[1].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    VkRenderPassCreateInfo ri;
    memset(&ri, 0, sizeof ri);
    ri.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    ri.attachmentCount = depth ? 2 : 1;
    ri.pAttachments = at;
    ri.subpassCount = 1;
    ri.pSubpasses = &sp;
    ri.dependencyCount = 2;
    ri.pDependencies = dep;
    VkRenderPass rp = VK_NULL_HANDLE;
    if (g_nrps == 24 || C->f.vkCreateRenderPass(C->dev, &ri, NULL, &rp) != VK_SUCCESS) { fail("vkCreateRenderPass"); return VK_NULL_HANDLE; }
    g_rps[g_nrps++] = (RpEnt){rp, depth, cop, dop};
    return rp;
}

static VkFramebuffer g_fb0;
static VkFramebuffer fb_make(Img *c, Img *d) {
    VkImageView views[2] = {c->view, d ? d->view : VK_NULL_HANDLE};
    VkFramebufferCreateInfo fi;
    memset(&fi, 0, sizeof fi);
    fi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fi.renderPass = get_rp(d != NULL, 0, 0);
    fi.attachmentCount = d ? 2 : 1;
    fi.pAttachments = views;
    fi.width = c->w;
    fi.height = c->h;
    fi.layers = 1;
    VkFramebuffer fb = VK_NULL_HANDLE;
    if (C->f.vkCreateFramebuffer(C->dev, &fi, NULL, &fb) != VK_SUCCESS) fail("vkCreateFramebuffer");
    return fb;
}

/* os anexos do alvo atual do GL (fb 0 ou o FBO ligado); 0 se incompleto */
static int cur_target(Img **c, Img **d, VkFramebuffer *fb) {
    if (!b_fbo) {
        if (!g_default_fb) return 0;
        if (!g_fb0) g_fb0 = fb_make(g_default_fb, NULL);
        *c = g_default_fb; *d = NULL; *fb = g_fb0;
        return 1;
    }
    Fbo *f = fbo_of(b_fbo);
    Tex *t = f ? tex_of(f->color) : NULL;
    if (!t || !t->img) return 0;
    Rb *r = rb_of(f->depth);
    Img *di = r ? r->img : NULL;
    if (f->fb && (f->fbc != t->img || f->fbd != di)) { defer_fb(f->fb); f->fb = VK_NULL_HANDLE; }
    if (!f->fb) { f->fb = fb_make(t->img, di); f->fbc = t->img; f->fbd = di; }
    *c = t->img; *d = di; *fb = f->fb;
    return f->fb != VK_NULL_HANDLE;
}

static void pass_end(void) {
    if (!P.active) return;
    C->f.vkCmdEndRenderPass(cb_get(1));
    P.color->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    if (P.depth) P.depth->layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    P.active = 0;
    P.draws = 0;
    P.bound_pipe = VK_NULL_HANDLE;
    P.vp_set = 0;
}

static void apply_vp(void) {
    VkCommandBuffer cb = cb_get(1);
    VkViewport vp = {(float)g_vp[0], (float)g_vp[1], (float)g_vp[2], (float)g_vp[3], 0.0f, 1.0f};
    if (vp.width < 1) vp.width = 1;
    if (vp.height < 1) vp.height = 1;
    int sx = 0, sy = 0, sw = P.w, sh = P.h;
    if (g_sc_on) { sx = g_sc[0]; sy = g_sc[1]; sw = g_sc[2]; sh = g_sc[3]; }
    if (sx < 0) { sw += sx; sx = 0; }
    if (sy < 0) { sh += sy; sy = 0; }
    if (sx > P.w) sx = P.w;
    if (sy > P.h) sy = P.h;
    if (sx + sw > P.w) sw = P.w - sx;
    if (sy + sh > P.h) sh = P.h - sy;
    if (sw < 0) sw = 0;
    if (sh < 0) sh = 0;
    VkRect2D sc = {{sx, sy}, {(uint32_t)sw, (uint32_t)sh}};
    C->f.vkCmdSetViewport(cb, 0, 1, &vp);
    C->f.vkCmdSetScissor(cb, 0, 1, &sc);
    P.vp_set = 1;
}

/* abre o passe do alvo atual (com a limpeza pendente como operacao de carga) */
static int pass_begin(void) {
    if (P.active) return 1;
    Img *c, *d;
    VkFramebuffer fb;
    if (!cur_target(&c, &d, &fb)) { fail("alvo de render incompleto"); return 0; }
    VkCommandBuffer cb = cb_get(1);
    int cop = P.pend_color ? 1 : 0, dop = d ? (P.pend_depth ? 1 : 0) : 0;
    if (c->layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && cop == 0) img_to(cb, c, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if (d && d->layout != VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL && dop == 0) img_to(cb, d, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    VkClearValue cv[2];
    memset(cv, 0, sizeof cv);
    memcpy(cv[0].color.float32, P.pc, 16);
    cv[1].depthStencil.depth = P.pd;
    VkRenderPassBeginInfo bi = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, NULL, get_rp(d != NULL, cop, dop), fb, {{0, 0}, {c->w, c->h}}, d ? 2u : 1u, cv};
    if (!bi.renderPass) return 0;
    C->f.vkCmdBeginRenderPass(cb, &bi, VK_SUBPASS_CONTENTS_INLINE);
    P.active = 1;
    P.target = b_fbo;
    P.color = c; P.depth = d; P.w = c->w; P.h = c->h; P.draws = 0;
    P.pend_color = P.pend_depth = 0;
    P.bound_pipe = VK_NULL_HANDLE;
    P.vp_set = 0;
    c->used = g_serial;
    g_stat_passes++;
    return 1;
}

/* o alvo atual mudou? (antes de trocar o FBO ligado ou de ler) */
static void pass_settle(void) {
    if (P.pend_color || P.pend_depth) {
        if (pass_begin()) pass_end();
        P.pend_color = P.pend_depth = 0;
    }
    pass_end();
}

/* ---------------------------------------------------------------- pipelines */
typedef struct {
    uint8_t vs, fs, topo, hasdepth;
    uint8_t blend, depth_on, depth_w, depth_op, cull, front, zto, nattr;
    uint8_t ben[MAXATTR];
    uint32_t afmt[MAXATTR], astride[MAXATTR];
    uint32_t cmask;
    uint32_t beq[2], bf[4];
    uint32_t vspec[6], fspec[11];
} PipeKey;
typedef struct { uint64_t h; PipeKey k; VkPipeline p; int used; } PipeEnt;
#define PIPE_SLOTS 4096
static PipeEnt *g_pipes;
static VkShaderModule g_mods[VKGL_KIND_COUNT];

static const uint32_t *spirv_of(int kind, size_t *sz) {
    switch (kind) {
    case VKGL_VS_GENERAL: *sz = gs_vert_spv_size; return gs_vert_spv;
    case VKGL_VS_NAT: *sz = gs_nat_vert_spv_size; return gs_nat_vert_spv;
    case VKGL_VS_BLIT: *sz = gs_blit_vert_spv_size; return gs_blit_vert_spv;
    case VKGL_FS_VAR: *sz = gs_frag_spv_size; return gs_frag_spv;
    case VKGL_FS_UBER: *sz = gs_uber_frag_spv_size; return gs_uber_frag_spv;
    case VKGL_FS_BLIT: *sz = gs_blit_frag_spv_size; return gs_blit_frag_spv;
    case VKGL_FS_COPY: *sz = gs_copy_frag_spv_size; return gs_copy_frag_spv;
    case VKGL_FS_GRADE: *sz = gs_grade_frag_spv_size; return gs_grade_frag_spv;
    case VKGL_FS_GRADE_LIN: *sz = gs_grade_lin_frag_spv_size; return gs_grade_lin_frag_spv;
    case VKGL_FS_DEFL: *sz = gs_defl_frag_spv_size; return gs_defl_frag_spv;
    case VKGL_FS_DEFL_GRADE: *sz = gs_defl_grade_frag_spv_size; return gs_defl_grade_frag_spv;
    }
    return NULL;
}
static VkShaderModule mod_of(int kind) {
    if (g_mods[kind]) return g_mods[kind];
    size_t sz;
    const uint32_t *code = spirv_of(kind, &sz);
    VkShaderModuleCreateInfo mi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0, sz, code};
    if (!code || C->f.vkCreateShaderModule(C->dev, &mi, NULL, &g_mods[kind]) != VK_SUCCESS) fail("modulo SPIR-V %d", kind);
    return g_mods[kind];
}

static uint64_t hash_bytes(const void *p, size_t n) {
    const uint8_t *b = p;
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull;
    return h ? h : 1;
}

static VkBlendFactor bfac(GLenum f) {
    switch (f) {
    case GL_ZERO: return VK_BLEND_FACTOR_ZERO;
    case GL_ONE: return VK_BLEND_FACTOR_ONE;
    case GL_SRC_COLOR: return VK_BLEND_FACTOR_SRC_COLOR;
    case GL_ONE_MINUS_SRC_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case GL_DST_COLOR: return VK_BLEND_FACTOR_DST_COLOR;
    case GL_ONE_MINUS_DST_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case GL_SRC_ALPHA: return VK_BLEND_FACTOR_SRC_ALPHA;
    case GL_ONE_MINUS_SRC_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case GL_DST_ALPHA: return VK_BLEND_FACTOR_DST_ALPHA;
    case GL_ONE_MINUS_DST_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case GL_SRC_ALPHA_SATURATE: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    default: fail("fator de mistura GL 0x%x nao suportado", f); return VK_BLEND_FACTOR_ONE;
    }
}
static VkBlendOp bop(GLenum e) {
    switch (e) {
    case GL_FUNC_ADD: return VK_BLEND_OP_ADD;
    case GL_FUNC_SUBTRACT: return VK_BLEND_OP_SUBTRACT;
    case GL_FUNC_REVERSE_SUBTRACT: return VK_BLEND_OP_REVERSE_SUBTRACT;
    default: fail("equacao de mistura GL 0x%x nao suportada", e); return VK_BLEND_OP_ADD;
    }
}

static int attr_format(const Attr *a) {
    if (a->type == GL_FLOAT) {
        static const VkFormat f[5] = {0, VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32B32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT};
        return a->size >= 1 && a->size <= 4 ? (int)f[a->size] : 0;
    }
    if (a->type == GL_UNSIGNED_BYTE && a->norm) {
        static const VkFormat f[5] = {0, VK_FORMAT_R8_UNORM, VK_FORMAT_R8G8_UNORM, VK_FORMAT_R8G8B8_UNORM, VK_FORMAT_R8G8B8A8_UNORM};
        return a->size >= 1 && a->size <= 4 ? (int)f[a->size] : 0;
    }
    return 0;
}
static uint32_t attr_natural_stride(const Attr *a) { return (uint32_t)a->size * (a->type == GL_FLOAT ? 4u : 1u); }

static VkPipeline pipe_get(const PipeKey *k, const Prog *pg) {
    if (!g_pipes) g_pipes = calloc(PIPE_SLOTS, sizeof(PipeEnt));
    uint64_t h = hash_bytes(k, sizeof *k);
    uint32_t i = (uint32_t)h & (PIPE_SLOTS - 1);
    for (int n = 0; n < PIPE_SLOTS; n++, i = (i + 1) & (PIPE_SLOTS - 1)) {
        PipeEnt *e = &g_pipes[i];
        if (!e->used) break;
        if (e->h == h && !memcmp(&e->k, k, sizeof *k)) return e->p;
    }
    /* criar */
    VkPipelineShaderStageCreateInfo st[2];
    memset(st, 0, sizeof st);
    st[0].sType = st[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    st[0].module = mod_of(k->vs);
    st[0].pName = "main";
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    st[1].module = mod_of(k->fs);
    st[1].pName = "main";
    VkSpecializationMapEntry vme[6], fme[11];
    for (int j = 0; j < 6; j++) vme[j] = (VkSpecializationMapEntry){(uint32_t)j, (uint32_t)j * 4, 4};
    for (int j = 0; j < 11; j++) fme[j] = (VkSpecializationMapEntry){(uint32_t)j, (uint32_t)j * 4, 4};
    VkSpecializationInfo vsi = {6, vme, sizeof k->vspec, k->vspec}, fsi = {11, fme, sizeof k->fspec, k->fspec};
    if (k->vs != VKGL_VS_BLIT) st[0].pSpecializationInfo = &vsi;
    if (k->fs == VKGL_FS_VAR) st[1].pSpecializationInfo = &fsi;
    VkVertexInputBindingDescription vb[MAXATTR];
    VkVertexInputAttributeDescription va[MAXATTR];
    for (int j = 0; j < k->nattr; j++) {
        vb[j] = (VkVertexInputBindingDescription){(uint32_t)j, k->astride[j], VK_VERTEX_INPUT_RATE_VERTEX};
        va[j] = (VkVertexInputAttributeDescription){(uint32_t)j, (uint32_t)j, (VkFormat)k->afmt[j], 0};
    }
    VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, NULL, 0, k->nattr, vb, k->nattr, va};
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, NULL, 0, (VkPrimitiveTopology)k->topo, VK_FALSE};
    VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, NULL, 0, 1, NULL, 1, NULL};
    VkPipelineRasterizationStateCreateInfo rs;
    memset(&rs, 0, sizeof rs);
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = k->cull == 0 ? VK_CULL_MODE_NONE : k->cull == 1 ? VK_CULL_MODE_BACK_BIT : k->cull == 2 ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_FRONT_AND_BACK;
    /* medido no teste diferencial: sem inverter o y (as linhas dos alvos ficam como no GL), o sentido de enrolamento do Vulkan sai trocado em relacao ao GL */
    rs.frontFace = k->front ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, NULL, 0, VK_SAMPLE_COUNT_1_BIT};
    VkPipelineDepthStencilStateCreateInfo ds;
    memset(&ds, 0, sizeof ds);
    ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    ds.depthTestEnable = k->hasdepth && k->depth_on;
    ds.depthWriteEnable = k->hasdepth && k->depth_on && k->depth_w;
    ds.depthCompareOp = (VkCompareOp)k->depth_op;
    VkPipelineColorBlendAttachmentState cba;
    memset(&cba, 0, sizeof cba);
    cba.blendEnable = k->blend ? VK_TRUE : VK_FALSE;
    cba.srcColorBlendFactor = (VkBlendFactor)k->bf[0];
    cba.dstColorBlendFactor = (VkBlendFactor)k->bf[1];
    cba.srcAlphaBlendFactor = (VkBlendFactor)k->bf[2];
    cba.dstAlphaBlendFactor = (VkBlendFactor)k->bf[3];
    cba.colorBlendOp = (VkBlendOp)k->beq[0];
    cba.alphaBlendOp = (VkBlendOp)k->beq[1];
    cba.colorWriteMask = k->cmask;
    VkPipelineColorBlendStateCreateInfo cb = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, NULL, 0, VK_FALSE, VK_LOGIC_OP_COPY, 1, &cba};
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, NULL, 0, 2, dyn};
    VkGraphicsPipelineCreateInfo gi;
    memset(&gi, 0, sizeof gi);
    gi.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gi.stageCount = 2;
    gi.pStages = st;
    gi.pVertexInputState = &vi;
    gi.pInputAssemblyState = &ia;
    gi.pViewportState = &vp;
    gi.pRasterizationState = &rs;
    gi.pMultisampleState = &ms;
    gi.pDepthStencilState = &ds;
    gi.pColorBlendState = &cb;
    gi.pDynamicState = &dy;
    gi.layout = g_layout;
    gi.renderPass = get_rp(k->hasdepth, 0, 0);
    VkPipeline p = VK_NULL_HANDLE;
    (void)pg;
    if (!gi.renderPass || C->f.vkCreateGraphicsPipelines(C->dev, g_pcache, 1, &gi, NULL, &p) != VK_SUCCESS) { fail("vkCreateGraphicsPipelines"); return VK_NULL_HANDLE; }
    g_stat_pipes++;
    i = (uint32_t)h & (PIPE_SLOTS - 1);
    for (int n = 0; n < PIPE_SLOTS; n++, i = (i + 1) & (PIPE_SLOTS - 1)) {
        if (!g_pipes[i].used) { g_pipes[i].used = 1; g_pipes[i].h = h; g_pipes[i].k = *k; g_pipes[i].p = p; return p; }
    }
    fail("tabela de pipelines cheia");
    return p;
}

/* ---------------------------------------------------------------- desenho */
static int g_ubo_valid;
static uint64_t g_ubo_serial;
static float g_ubo_last[VKGS_NSLOTS][4];
static Page *g_ubo_page;
static VkDeviceSize g_ubo_off;

static void note_range(Buf *b, size_t a, size_t e) {
    if (e > b->size) e = b->size;
    if (a >= e) return;
    if (b->nused == 8) {   /* junta tudo numa faixa so */
        size_t lo = b->used[0].a, hi = b->used[0].b;
        for (int i = 1; i < 8; i++) { if (b->used[i].a < lo) lo = b->used[i].a; if (b->used[i].b > hi) hi = b->used[i].b; }
        b->used[0] = (Range){lo, hi};
        b->nused = 1;
    }
    b->used[b->nused++] = (Range){a, e};
}

static int vertex_state_bits(const Prog *pg, PipeKey *k, VkBuffer *bufs, VkDeviceSize *offs, uint32_t first, uint32_t count, int indexed) {
    int nattr = pg->kind[0] == VKGL_VS_GENERAL ? 5 : pg->kind[0] == VKGL_VS_NAT ? 3 : 2;
    k->nattr = (uint8_t)nattr;
    for (int i = 0; i < nattr; i++) {
        const Attr *a = &g_attr[i];
        Buf *b = a->en ? buf_of(a->buf) : NULL;
        int client = a->en && !a->buf;   /* dados na memoria do jogo (sem VBO): copiados para o anel neste desenho */
        int fmt = b || client ? attr_format(a) : 0;
        if (client && fmt) {
            if (indexed || !a->ptr) { fail("atributo %d na memoria do cliente com indices nao e suportado", i); return 0; }
            size_t stride = a->stride ? (size_t)a->stride : attr_natural_stride(a), lo = (size_t)first * stride;
            size_t hi = ((size_t)first + count - 1) * stride + attr_natural_stride(a);
            Reg r = reg_alloc(hi, 16);
            if (!r.ptr) return 0;
            memcpy(r.ptr + lo, (const uint8_t *)a->ptr + lo, hi - lo);
            k->afmt[i] = (uint32_t)fmt;
            k->astride[i] = (uint32_t)stride;
            k->ben[i] = 1;
            bufs[i] = r.buf;
            offs[i] = r.off;
            continue;
        }
        if (a->en && (!b || !fmt)) { fail("atributo %d: formato/buffer nao suportado (tipo 0x%x, %d componentes, normalizado %d, buffer %u)", i, a->type, a->size, a->norm, a->buf); return 0; }
        if (b) {
            uint32_t stride = a->stride ? (uint32_t)a->stride : attr_natural_stride(a);
            k->afmt[i] = (uint32_t)fmt;
            k->astride[i] = stride;
            k->ben[i] = 1;
            bufs[i] = b->r.buf;
            offs[i] = b->r.off + a->ptr;
            if (indexed) note_range(b, a->ptr, b->size);
            else note_range(b, a->ptr + (size_t)first * stride, a->ptr + (size_t)(first + count) * stride);
        } else {
            k->afmt[i] = VK_FORMAT_R32G32B32A32_SFLOAT;
            k->astride[i] = 0;
            bufs[i] = g_zero_attr.buf;
            offs[i] = g_zero_attr.off;
        }
    }
    return 1;
}

/* o fragment shader do programa le a textura? */
static int prog_samples(const Prog *pg) {
    if (pg->kind[1] == VKGL_FS_VAR) return pg->fspec[0] != 0;
    if (pg->kind[1] == VKGL_FS_UBER) return pg->s[VKGS_S_U_TEXTURED][0] > 0.5f;
    return 1;
}

static int draw_common(GLenum mode, GLint first, GLsizei count, GLenum itype, const void *ioff) {
    if (g_failed) return 0;
    Prog *pg = prog_of(b_prog);
    if (!pg || !pg->ok) { glerror(GL_INVALID_OPERATION); return 0; }
    if (count <= 0) return 1;
    int indexed = itype != 0;
    PipeKey k;
    memset(&k, 0, sizeof k);
    VkBuffer vbufs[MAXATTR];
    VkDeviceSize voffs[MAXATTR];
    if (!vertex_state_bits(pg, &k, vbufs, voffs, (uint32_t)first, (uint32_t)count, indexed)) return 0;
    VkIndexType itp = VK_INDEX_TYPE_UINT32;
    Buf *ib = NULL;
    if (indexed) {
        ib = buf_of(b_elem);
        if (!ib || (itype != GL_UNSIGNED_INT && itype != GL_UNSIGNED_SHORT)) { fail("indices nao suportados"); return 0; }
        itp = itype == GL_UNSIGNED_INT ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16;
        size_t o = (size_t)(uintptr_t)ioff, es = itype == GL_UNSIGNED_INT ? 4 : 2;
        note_range(ib, o, o + (size_t)count * es);
    }
    /* o alvo e o passe */
    Img *tc, *td;
    VkFramebuffer fbx;
    if (!cur_target(&tc, &td, &fbx)) { fail("desenho num alvo incompleto"); return 0; }
    if (P.active && (P.color != tc || P.depth != td)) pass_end();
    if (P.active && P.target != (int)b_fbo) pass_end();
    if (!P.active && !pass_begin()) return 0;
    VkCommandBuffer cb = cb_get(1);
    /* a textura */
    Tex *t = prog_samples(pg) ? tex_of(b_tex) : NULL;   /* uma textura apenas ligada, que o shader nao le, nao conta (o GL aceita) */
    Img *timg = t && t->img ? t->img : g_white;
    int si = t && t->img ? samp_index(t->minf, t->magf, t->ws, t->wt) : samp_index(GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    if (timg == tc) { fail("amostragem do proprio alvo (o jogo deveria ter feito uma copia antes)"); return 0; }
    VkDescriptorSet tset = img_dset(timg, si);
    if (!tset) return 0;
    if (timg->layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) { fail("textura em layout %d no desenho", (int)timg->layout); return 0; }
    timg->used = g_serial;
    /* o pipeline */
    k.vs = (uint8_t)pg->kind[0];
    k.fs = (uint8_t)pg->kind[1];
    k.topo = mode == GL_POINTS ? VK_PRIMITIVE_TOPOLOGY_POINT_LIST : mode == GL_LINES ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : mode == GL_LINE_STRIP ? VK_PRIMITIVE_TOPOLOGY_LINE_STRIP
             : mode == GL_TRIANGLES ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    if (mode != GL_POINTS && mode != GL_LINES && mode != GL_LINE_STRIP && mode != GL_TRIANGLES && mode != GL_TRIANGLE_STRIP) { fail("primitiva GL 0x%x nao suportada", mode); return 0; }
    k.hasdepth = td != NULL;
    k.blend = (uint8_t)g_blend_on;
    k.depth_on = (uint8_t)g_depth_on;
    k.depth_w = (uint8_t)g_dmask;
    k.depth_op = (uint8_t)(g_dfunc - GL_NEVER);
    k.cull = !g_cull_on ? 0 : g_cullface == GL_BACK ? 1 : g_cullface == GL_FRONT ? 2 : 3;
    k.front = g_front == GL_CW;
    k.zto = (uint8_t)g_zto;
    k.cmask = (uint32_t)g_cmask;
    k.beq[0] = bop(g_beq[0]); k.beq[1] = bop(g_beq[1]);
    for (int i = 0; i < 4; i++) k.bf[i] = bfac(g_bf[i]);
    if (g_failed) return 0;
    memcpy(k.vspec, pg->vspec, sizeof pg->vspec);
    k.vspec[5] = k.zto;
    memcpy(k.fspec, pg->fspec, sizeof k.fspec);
    VkPipeline pipe = pipe_get(&k, pg);
    if (!pipe) return 0;
    /* uniforms */
    if (!g_ubo_valid || g_ubo_serial != g_serial || memcmp(g_ubo_last, pg->s, sizeof pg->s)) {
        Reg r = reg_alloc(UBO_BYTES, 256);
        if (!r.ptr) return 0;
        memcpy(r.ptr, pg->s, sizeof pg->s);
        memcpy(g_ubo_last, pg->s, sizeof pg->s);
        g_ubo_page = r.pg;
        g_ubo_off = r.off;
        g_ubo_serial = g_serial;
        g_ubo_valid = 1;
    }
    VkDescriptorSet uset = page_ubo_set(g_ubo_page);
    if (!uset) return 0;
    if (P.bound_pipe != pipe) { C->f.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe); P.bound_pipe = pipe; }
    apply_vp();
    C->f.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, g_layout, 0, 1, &tset, 0, NULL);
    uint32_t dyn = (uint32_t)g_ubo_off;
    C->f.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, g_layout, 1, 1, &uset, 1, &dyn);
    for (int i = 0; i < k.nattr; i++) C->f.vkCmdBindVertexBuffers(cb, (uint32_t)i, 1, &vbufs[i], &voffs[i]);
    if (indexed) {
        C->f.vkCmdBindIndexBuffer(cb, ib->r.buf, ib->r.off + (VkDeviceSize)(uintptr_t)ioff, itp);
        C->f.vkCmdDrawIndexed(cb, (uint32_t)count, 1, 0, 0, 0);
    } else {
        C->f.vkCmdDraw(cb, (uint32_t)count, 1, (uint32_t)first, 0);
    }
    P.draws++;
    return 1;
}

/* ---------------------------------------------------------------- estado simples */
GLenum glGetError(void) { GLenum e = g_glerr; g_glerr = 0; return e; }
const GLubyte *glGetString(GLenum n) {
    static char renderer[300];
    switch (n) {
    case GL_VENDOR: return (const GLubyte *)"vkgl";
    case GL_RENDERER: snprintf(renderer, sizeof renderer, "%s (Vulkan, vkgl)", C ? C->props.deviceName : "?"); return (const GLubyte *)renderer;
    case GL_VERSION: return (const GLubyte *)"OpenGL ES 2.0 vkgl";
    case GL_EXTENSIONS: return (const GLubyte *)"GL_EXT_clip_control GL_OES_standard_derivatives";
    default: return (const GLubyte *)"";
    }
}
void glViewport(GLint x, GLint y, GLsizei w, GLsizei h) { g_vp[0] = x; g_vp[1] = y; g_vp[2] = w; g_vp[3] = h; }
void glScissor(GLint x, GLint y, GLsizei w, GLsizei h) { g_sc[0] = x; g_sc[1] = y; g_sc[2] = w; g_sc[3] = h; }
static void set_cap(GLenum cap, int on) {
    switch (cap) {
    case GL_BLEND: g_blend_on = on; break;
    case GL_DEPTH_TEST: g_depth_on = on; break;
    case GL_CULL_FACE: g_cull_on = on; break;
    case GL_SCISSOR_TEST: g_sc_on = on; break;
    default: break;   /* GL_DITHER etc.: sem efeito aqui */
    }
}
void glEnable(GLenum cap) { set_cap(cap, 1); }
void glDisable(GLenum cap) { set_cap(cap, 0); }
void glBlendFunc(GLenum s, GLenum d) { g_bf[0] = g_bf[2] = s; g_bf[1] = g_bf[3] = d; }
void glBlendFuncSeparate(GLenum sc, GLenum dc, GLenum sa, GLenum da) { g_bf[0] = sc; g_bf[1] = dc; g_bf[2] = sa; g_bf[3] = da; }
void glBlendEquationSeparate(GLenum c, GLenum a) { g_beq[0] = c; g_beq[1] = a; }
void glDepthFunc(GLenum f) { g_dfunc = f; }
void glDepthMask(GLboolean m) { g_dmask = m != 0; }
void glDepthRangef(GLfloat n, GLfloat f) { if (n != 0.0f || f != 1.0f) fail("glDepthRangef(%g, %g): so [0, 1] e suportado", n, f); }
void glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) { g_cmask = (r ? 1 : 0) | (g ? 2 : 0) | (b ? 4 : 0) | (a ? 8 : 0); }
void glCullFace(GLenum f) { g_cullface = f; }
void glFrontFace(GLenum f) { g_front = f; }
void glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { g_clearc[0] = r; g_clearc[1] = g; g_clearc[2] = b; g_clearc[3] = a; }
void glClearDepthf(GLfloat d) { g_cleard = d; }
void glPixelStorei(GLenum p, GLint v) { (void)p; (void)v; }   /* RGBA8 com 4 bytes por pixel: o alinhamento nao muda nada */
void glActiveTexture(GLenum u) { if (u != GL_TEXTURE0) fail("so a unidade de textura 0 e suportada"); }
void glFlush(void) { if (!g_failed) submit(0); }

/* ---------------------------------------------------------------- limpeza */
void glClear(GLbitfield mask) {
    if (g_failed) return;
    Img *c, *d;
    VkFramebuffer fb;
    if (!cur_target(&c, &d, &fb)) { glerror(GL_INVALID_FRAMEBUFFER_OPERATION); return; }
    int docol = (mask & GL_COLOR_BUFFER_BIT) != 0, dodep = (mask & GL_DEPTH_BUFFER_BIT) != 0 && d != NULL && g_dmask;
    if (docol && g_cmask != 15) { fail("glClear com mascara de cor 0x%x", g_cmask); return; }
    if (!docol && !dodep) return;
    if (P.active && (P.target != (int)b_fbo || P.color != c || P.depth != d)) pass_end();
    int partial = 0;
    int sx = 0, sy = 0, sw = (int)c->w, sh = (int)c->h;
    if (g_sc_on) {
        sx = g_sc[0]; sy = g_sc[1]; sw = g_sc[2]; sh = g_sc[3];
        if (sx < 0) { sw += sx; sx = 0; }
        if (sy < 0) { sh += sy; sy = 0; }
        if (sx + sw > (int)c->w) sw = (int)c->w - sx;
        if (sy + sh > (int)c->h) sh = (int)c->h - sy;
        if (sw <= 0 || sh <= 0) return;
        partial = !(sx == 0 && sy == 0 && sw == (int)c->w && sh == (int)c->h);
    }
    if (!P.active && !partial) {   /* vira a operacao de carga do proximo passe */
        if (docol) { P.pend_color = 1; memcpy(P.pc, g_clearc, 16); }
        if (dodep) { P.pend_depth = 1; P.pd = g_cleard; }
        return;
    }
    if (!P.active) { P.pend_color = P.pend_depth = 0; if (!pass_begin()) return; }
    VkClearAttachment ca[2];
    int n = 0;
    if (docol) { ca[n].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; ca[n].colorAttachment = 0; memcpy(ca[n].clearValue.color.float32, g_clearc, 16); n++; }
    if (dodep) { ca[n].aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT; ca[n].colorAttachment = 0; ca[n].clearValue.depthStencil = (VkClearDepthStencilValue){g_cleard, 0}; n++; }
    VkClearRect cr = {{{sx, sy}, {(uint32_t)sw, (uint32_t)sh}}, 0, 1};
    C->f.vkCmdClearAttachments(cb_get(1), n, ca, 1, &cr);
    P.draws++;
}

/* ---------------------------------------------------------------- buffers */
void glGenBuffers(GLsizei n, GLuint *ids) { for (GLsizei i = 0; i < n; i++) ids[i] = buf_new(); }
void glDeleteBuffers(GLsizei n, const GLuint *ids) { for (GLsizei i = 0; i < n; i++) if (buf_of(ids[i])) g_buf[ids[i]].alive = 0; }
void glBindBuffer(GLenum t, GLuint id) { if (t == GL_ARRAY_BUFFER) b_arr = id; else if (t == GL_ELEMENT_ARRAY_BUFFER) b_elem = id; else glerror(GL_INVALID_ENUM); }
static Buf *buf_bound(GLenum t) { return buf_of(t == GL_ARRAY_BUFFER ? b_arr : b_elem); }
void glBufferData(GLenum t, GLsizeiptr size, const void *data, GLenum usage) {
    (void)usage;
    Buf *b = buf_bound(t);
    if (!b) { glerror(GL_INVALID_OPERATION); return; }
    Reg r = reg_alloc((size_t)size, 16);
    if (!r.ptr) return;
    if (data) memcpy(r.ptr, data, (size_t)size);
    b->r = r;
    b->size = (size_t)size;
    b->nused = 0;
}
void glBufferSubData(GLenum t, GLintptr off, GLsizeiptr size, const void *data) {
    Buf *b = buf_bound(t);
    if (!b || off < 0 || (size_t)(off + size) > b->size) { glerror(GL_INVALID_VALUE); return; }
    int overlap = 0;
    for (int i = 0; i < b->nused; i++)
        if ((size_t)off < b->used[i].b && (size_t)(off + size) > b->used[i].a) overlap = 1;
    /* a regiao ainda e a desta submissao? senao (foi enviada e a GPU pode estar lendo) tambem copia antes */
    int own = 0;
    for (Page *p = sub()->pages; p; p = p->next) if (p == b->r.pg) own = 1;
    if (overlap || !own) {
        Reg r = reg_alloc(b->size, 16);
        if (!r.ptr) return;
        memcpy(r.ptr, b->r.ptr, b->size);
        b->r = r;
        b->nused = 0;
    }
    memcpy(b->r.ptr + off, data, (size_t)size);
}
void glVertexAttribPointer(GLuint i, GLint size, GLenum type, GLboolean norm, GLsizei stride, const void *ptr) {
    if (i >= 8) { glerror(GL_INVALID_VALUE); return; }
    g_attr[i].buf = b_arr; g_attr[i].size = size; g_attr[i].type = type; g_attr[i].norm = norm != 0; g_attr[i].stride = stride; g_attr[i].ptr = (size_t)(uintptr_t)ptr;
}
void glEnableVertexAttribArray(GLuint i) { if (i < 8) g_attr[i].en = 1; }
void glDisableVertexAttribArray(GLuint i) { if (i < 8) g_attr[i].en = 0; }
void glDrawArrays(GLenum mode, GLint first, GLsizei count) { draw_common(mode, first, count, 0, NULL); }
void glDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices) { draw_common(mode, 0, count, type, indices); }

/* ---------------------------------------------------------------- texturas */
void glGenTextures(GLsizei n, GLuint *ids) { for (GLsizei i = 0; i < n; i++) ids[i] = tex_new(); }
void glDeleteTextures(GLsizei n, const GLuint *ids) {
    for (GLsizei i = 0; i < n; i++) {
        Tex *t = tex_of(ids[i]);
        if (!t) continue;
        if (P.active && P.color == t->img) pass_end();
        defer_img(t->img);
        t->img = NULL;
        t->alive = 0;
        if (b_tex == ids[i]) b_tex = 0;
    }
}
void glBindTexture(GLenum target, GLuint id) { (void)target; b_tex = id; }
void glTexParameteri(GLenum target, GLenum pname, GLint v) {
    (void)target;
    Tex *t = tex_of(b_tex);
    if (!t) { glerror(GL_INVALID_OPERATION); return; }
    if (pname == GL_TEXTURE_MIN_FILTER) t->minf = (GLenum)v;
    else if (pname == GL_TEXTURE_MAG_FILTER) t->magf = (GLenum)v;
    else if (pname == GL_TEXTURE_WRAP_S) t->ws = (GLenum)v;
    else if (pname == GL_TEXTURE_WRAP_T) t->wt = (GLenum)v;
}

static GLuint fbo_of_tex(GLuint texid) {
    for (GLuint i = 1; i < g_nfbo; i++) if (g_fbo[i].alive && g_fbo[i].color == texid) return i;
    return 0;
}

void glTexImage2D(GLenum target, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint border, GLenum format, GLenum type, const void *data) {
    (void)target; (void)ifmt; (void)border;
    Tex *t = tex_of(b_tex);
    if (!t) { glerror(GL_INVALID_OPERATION); return; }
    if (level != 0 || format != GL_RGBA || type != GL_UNSIGNED_BYTE) { fail("glTexImage2D: so RGBA/UNSIGNED_BYTE no nivel 0 (nivel %d, formato 0x%x, tipo 0x%x)", level, format, type); return; }
    if (w <= 0 || h <= 0) { glerror(GL_INVALID_VALUE); return; }
    Img *old = t->img;
    if (old && P.active && P.color == old) pass_end();
    Img *im = img_new((uint32_t)w, (uint32_t)h, 1, VK_FORMAT_R8G8B8A8_UNORM, TEX_USAGE, VK_IMAGE_ASPECT_COLOR_BIT);
    if (!im) return;
    if (data) img_upload(im, 0, 0, w, h, data);
    else img_to(cb_get(0), im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    t->img = im;
    defer_img(old);
}

/* dá a textura uma imagem nova se a atual ja foi usada nesta submissao (copiando o conteudo), para um envio nao alterar o que os desenhos ja gravados veem */
static int tex_version_for_write(Tex *t) {
    Img *o = t->img;
    if (o->used != g_serial) return 1;
    Img *n = img_new(o->w, o->h, o->levels, o->fmt, TEX_USAGE, o->aspect);
    if (!n) return 0;
    VkCommandBuffer cb = cb_get(0);
    img_to(cb, o, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    img_to(cb, n, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy rg[16];
    for (uint32_t i = 0; i < o->levels && i < 16; i++) {
        memset(&rg[i], 0, sizeof rg[i]);
        rg[i].srcSubresource = rg[i].dstSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1};
        rg[i].extent = (VkExtent3D){o->w >> i ? o->w >> i : 1, o->h >> i ? o->h >> i : 1, 1};
    }
    C->f.vkCmdCopyImage(cb, o->im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, n->im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, o->levels, rg);
    img_to(cb, o, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    t->img = n;
    defer_img(o);
    return 1;
}

/* pixels da CPU para dentro de uma textura que e alvo de render: um desenho no passe do alvo (a ordem do GL fica) */
static void copy_into_target(GLuint fid, int x, int y, int w, int h, const void *px) {
    Fbo *f = fbo_of(fid);
    Tex *t = f ? tex_of(f->color) : NULL;
    if (!t || !t->img) { fail("copia para alvo sem imagem"); return; }
    if ((P.active && P.target != (int)fid) || ((P.pend_color || P.pend_depth) && (int)b_fbo != (int)fid)) pass_settle();
    GLuint save_fbo = b_fbo;
    int save_vp[4], save_sc[4], save_son = g_sc_on;
    memcpy(save_vp, g_vp, sizeof save_vp);
    memcpy(save_sc, g_sc, sizeof save_sc);
    b_fbo = fid;
    Img *tmp = img_new((uint32_t)w, (uint32_t)h, 1, VK_FORMAT_R8G8B8A8_UNORM, TEX_USAGE, VK_IMAGE_ASPECT_COLOR_BIT);
    if (!tmp) { b_fbo = save_fbo; return; }
    img_upload(tmp, 0, 0, w, h, px);
    Img *c, *d;
    VkFramebuffer fb;
    if (!cur_target(&c, &d, &fb)) { fail("alvo da copia incompleto"); b_fbo = save_fbo; defer_img(tmp); return; }
    if (P.active && (P.color != c || P.depth != d)) pass_end();
    if (!P.active && !pass_begin()) { b_fbo = save_fbo; defer_img(tmp); return; }
    VkCommandBuffer cb = cb_get(1);
    g_vp[0] = x; g_vp[1] = y; g_vp[2] = w; g_vp[3] = h;
    g_sc_on = 0;
    apply_vp();
    PipeKey k;
    memset(&k, 0, sizeof k);
    k.vs = VKGL_VS_BLIT; k.fs = VKGL_FS_COPY; k.topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; k.hasdepth = d != NULL;
    k.depth_op = VK_COMPARE_OP_ALWAYS; k.cmask = 15; k.nattr = 2;
    k.beq[0] = k.beq[1] = VK_BLEND_OP_ADD;
    k.bf[0] = k.bf[2] = VK_BLEND_FACTOR_ONE; k.bf[1] = k.bf[3] = VK_BLEND_FACTOR_ZERO;
    for (int i = 0; i < 2; i++) { k.afmt[i] = VK_FORMAT_R32G32_SFLOAT; k.astride[i] = 16; }
    VkPipeline pipe = pipe_get(&k, NULL);
    Reg vr = reg_alloc(6 * 16, 16), ur = reg_alloc(UBO_BYTES, 256);
    if (pipe && vr.ptr && ur.ptr) {
        static const float q[6][4] = {{-1, -1, 0, 0}, {1, -1, 1, 0}, {-1, 1, 0, 1}, {-1, 1, 0, 1}, {1, -1, 1, 0}, {1, 1, 1, 1}};
        memcpy(vr.ptr, q, sizeof q);
        memset(ur.ptr, 0, UBO_BYTES);
        VkDescriptorSet uset = page_ubo_set(ur.pg);
        int si = samp_index(GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
        VkDescriptorSet tset = img_dset(tmp, si);
        if (uset && tset) {
            tmp->used = g_serial;
            C->f.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
            P.bound_pipe = pipe;
            C->f.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, g_layout, 0, 1, &tset, 0, NULL);
            uint32_t dyn = (uint32_t)ur.off;
            C->f.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, g_layout, 1, 1, &uset, 1, &dyn);
            VkBuffer vb[2] = {vr.buf, vr.buf};
            VkDeviceSize vo[2] = {vr.off, vr.off + 8};
            C->f.vkCmdBindVertexBuffers(cb, 0, 2, vb, vo);
            C->f.vkCmdDraw(cb, 6, 1, 0, 0);
            P.draws++;
            g_ubo_valid = 0;
        }
    }
    defer_img(tmp);
    b_fbo = save_fbo;
    memcpy(g_vp, save_vp, sizeof g_vp);
    memcpy(g_sc, save_sc, sizeof g_sc);
    g_sc_on = save_son;
}

void glTexSubImage2D(GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, const void *data) {
    (void)target;
    Tex *t = tex_of(b_tex);
    if (!t || !t->img) { glerror(GL_INVALID_OPERATION); return; }
    if (level != 0 || format != GL_RGBA || type != GL_UNSIGNED_BYTE) { fail("glTexSubImage2D: so RGBA/UNSIGNED_BYTE no nivel 0"); return; }
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || (uint32_t)(x + w) > t->img->w || (uint32_t)(y + h) > t->img->h) { glerror(GL_INVALID_VALUE); return; }
    GLuint fid = fbo_of_tex(b_tex);
    if (fid) { copy_into_target(fid, x, y, w, h, data); return; }
    if (!tex_version_for_write(t)) return;
    VkCommandBuffer cb = cb_get(0);
    (void)cb;
    Reg r = reg_alloc((size_t)w * h * 4, 4);
    if (!r.ptr) return;
    memcpy(r.ptr, data, (size_t)w * h * 4);
    cb = cb_get(0);
    img_to(cb, t->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy rg;
    memset(&rg, 0, sizeof rg);
    rg.bufferOffset = r.off;
    rg.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    rg.imageOffset = (VkOffset3D){x, y, 0};
    rg.imageExtent = (VkExtent3D){(uint32_t)w, (uint32_t)h, 1};
    C->f.vkCmdCopyBufferToImage(cb, r.buf, t->img->im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
    img_to(cb, t->img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void glGenerateMipmap(GLenum target) {
    (void)target;
    Tex *t = tex_of(b_tex);
    if (!t || !t->img) { glerror(GL_INVALID_OPERATION); return; }
    Img *o = t->img;
    uint32_t levels = 1;
    for (uint32_t m = o->w > o->h ? o->w : o->h; m > 1; m >>= 1) levels++;
    if (levels == o->levels) return;
    Img *n = img_new(o->w, o->h, levels, o->fmt, TEX_USAGE, VK_IMAGE_ASPECT_COLOR_BIT);
    if (!n) return;
    VkCommandBuffer cb = cb_get(0);
    img_to(cb, o, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    img_to(cb, n, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy rg = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {o->w, o->h, 1}};
    C->f.vkCmdCopyImage(cb, o->im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, n->im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
    img_to(cb, o, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    for (uint32_t i = 1; i < levels; i++) {
        VkImageMemoryBarrier b;
        memset(&b, 0, sizeof b);
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = n->im;
        b.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, i - 1, 1, 0, 1};
        C->f.vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &b);
        VkImageBlit bl;
        memset(&bl, 0, sizeof bl);
        bl.srcSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, i - 1, 0, 1};
        bl.srcOffsets[1] = (VkOffset3D){(int32_t)(o->w >> (i - 1) ? o->w >> (i - 1) : 1), (int32_t)(o->h >> (i - 1) ? o->h >> (i - 1) : 1), 1};
        bl.dstSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1};
        bl.dstOffsets[1] = (VkOffset3D){(int32_t)(o->w >> i ? o->w >> i : 1), (int32_t)(o->h >> i ? o->h >> i : 1), 1};
        C->f.vkCmdBlitImage(cb, n->im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, n->im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR);
    }
    /* o ultimo nivel esta em DST; os outros em SRC: tudo para leitura de shader */
    VkImageMemoryBarrier bs[2];
    memset(bs, 0, sizeof bs);
    for (int j = 0; j < 2; j++) {
        bs[j].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        bs[j].srcAccessMask = j ? VK_ACCESS_TRANSFER_WRITE_BIT : VK_ACCESS_TRANSFER_READ_BIT;
        bs[j].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        bs[j].oldLayout = j ? VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        bs[j].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        bs[j].srcQueueFamilyIndex = bs[j].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        bs[j].image = n->im;
    }
    bs[0].subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, levels - 1, 0, 1};
    bs[1].subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, levels - 1, 1, 0, 1};
    uint32_t nb = levels > 1 ? 2 : 1;
    if (levels == 1) { bs[0] = bs[1]; }
    C->f.vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, NULL, 0, NULL, nb, bs);
    n->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    t->img = n;
    defer_img(o);
}

/* ---------------------------------------------------------------- renderbuffers e framebuffers */
void glGenRenderbuffers(GLsizei n, GLuint *ids) { for (GLsizei i = 0; i < n; i++) ids[i] = rb_new(); }
void glDeleteRenderbuffers(GLsizei n, const GLuint *ids) {
    for (GLsizei i = 0; i < n; i++) {
        Rb *r = rb_of(ids[i]);
        if (!r) continue;
        if (P.active && P.depth == r->img) pass_end();
        defer_img(r->img);
        r->img = NULL;
        r->alive = 0;
    }
}
void glBindRenderbuffer(GLenum t, GLuint id) { (void)t; b_rb = id; }
void glRenderbufferStorage(GLenum t, GLenum fmt, GLsizei w, GLsizei h) {
    (void)t;
    Rb *r = rb_of(b_rb);
    if (!r) { glerror(GL_INVALID_OPERATION); return; }
    if (fmt != GL_DEPTH_COMPONENT16 && fmt != 0x81A6 && fmt != 0x81A7 && fmt != 0x8CAC) { fail("formato de renderbuffer 0x%x nao suportado", fmt); return; }
    if (r->img && P.active && P.depth == r->img) pass_end();
    Img *im = img_new((uint32_t)w, (uint32_t)h, 1, g_depth_fmt, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, g_depth_aspect);
    if (!im) return;
    img_to(cb_get(0), im, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    defer_img(r->img);
    r->img = im; r->w = w; r->h = h; r->fmt = fmt;
}
void glGenFramebuffers(GLsizei n, GLuint *ids) { for (GLsizei i = 0; i < n; i++) ids[i] = fbo_new(); }
void glDeleteFramebuffers(GLsizei n, const GLuint *ids) {
    for (GLsizei i = 0; i < n; i++) {
        Fbo *f = fbo_of(ids[i]);
        if (!f) continue;
        if (P.active && P.target == (int)ids[i]) pass_end();
        defer_fb(f->fb);
        f->fb = VK_NULL_HANDLE;
        f->alive = 0;
        if (b_fbo == ids[i]) b_fbo = 0;
    }
}
void glBindFramebuffer(GLenum t, GLuint id) {
    (void)t;
    if (id == b_fbo) return;
    if (P.pend_color || P.pend_depth) pass_settle();   /* a limpeza pendente vale para o alvo que estava ligado */
    b_fbo = id;
}
void glFramebufferTexture2D(GLenum t, GLenum att, GLenum textarget, GLuint tex, GLint level) {
    (void)t; (void)textarget;
    Fbo *f = fbo_of(b_fbo);
    if (!f || att != GL_COLOR_ATTACHMENT0 || level != 0) { glerror(GL_INVALID_OPERATION); return; }
    if (P.active && P.target == (int)b_fbo) pass_end();
    f->color = tex;
}
void glFramebufferRenderbuffer(GLenum t, GLenum att, GLenum rbt, GLuint rb) {
    (void)t; (void)rbt;
    Fbo *f = fbo_of(b_fbo);
    if (!f || att != GL_DEPTH_ATTACHMENT) { glerror(GL_INVALID_OPERATION); return; }
    if (P.active && P.target == (int)b_fbo) pass_end();
    f->depth = rb;
}
GLenum glCheckFramebufferStatus(GLenum t) {
    (void)t;
    if (!b_fbo) return GL_FRAMEBUFFER_COMPLETE;
    Fbo *f = fbo_of(b_fbo);
    Tex *c = f ? tex_of(f->color) : NULL;
    if (!c || !c->img) return GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT;
    Rb *d = rb_of(f->depth);
    if (d && d->img && (d->img->w != c->img->w || d->img->h != c->img->h)) return GL_FRAMEBUFFER_INCOMPLETE_DIMENSIONS;
    return GL_FRAMEBUFFER_COMPLETE;
}

/* ---------------------------------------------------------------- leitura de pixels */
void glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void *out) {
    if (g_failed) return;
    if (format != GL_RGBA || type != GL_UNSIGNED_BYTE) { fail("glReadPixels: so RGBA/UNSIGNED_BYTE"); return; }
    Img *c, *d;
    VkFramebuffer fb;
    if (!cur_target(&c, &d, &fb)) { glerror(GL_INVALID_FRAMEBUFFER_OPERATION); return; }
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || (uint32_t)(x + w) > c->w || (uint32_t)(y + h) > c->h) { glerror(GL_INVALID_VALUE); return; }
    pass_settle();
    submit(0);   /* o que foi desenhado ate aqui vai antes da leitura */
    Reg r = reg_alloc((size_t)w * h * 4, 4);
    if (!r.ptr) return;
    VkCommandBuffer cb = cb_get(0);
    img_to(cb, c, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy rg;
    memset(&rg, 0, sizeof rg);
    rg.bufferOffset = r.off;
    rg.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    rg.imageOffset = (VkOffset3D){x, y, 0};
    rg.imageExtent = (VkExtent3D){(uint32_t)w, (uint32_t)h, 1};
    C->f.vkCmdCopyImageToBuffer(cb, c->im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, r.buf, 1, &rg);
    img_to(cb, c, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    uint8_t *src = r.ptr;
    submit(1);
    memcpy(out, src, (size_t)w * h * 4);
}

/* ---------------------------------------------------------------- shaders e programas */
GLuint glCreateShader(GLenum type) { GLuint i = sh_new(); if (i) g_sh[i].type = type; return i; }
void glShaderSource(GLuint sh, GLsizei n, const GLchar *const *str, const GLint *len) {
    if (!sh || sh >= g_nsh || !g_sh[sh].alive) { glerror(GL_INVALID_VALUE); return; }
    size_t total = 1;
    for (GLsizei i = 0; i < n; i++) total += len && len[i] >= 0 ? (size_t)len[i] : strlen(str[i]);
    char *b = malloc(total), *p = b;
    for (GLsizei i = 0; i < n; i++) { size_t l = len && len[i] >= 0 ? (size_t)len[i] : strlen(str[i]); memcpy(p, str[i], l); p += l; }
    *p = 0;
    free(g_sh[sh].src);
    g_sh[sh].src = b;
}
void glCompileShader(GLuint sh) { (void)sh; }
void glGetShaderiv(GLuint sh, GLenum pname, GLint *v) {
    if (pname == GL_COMPILE_STATUS) *v = sh && sh < g_nsh && g_sh[sh].alive && g_sh[sh].src;
    else if (pname == GL_INFO_LOG_LENGTH) *v = 0;
    else *v = 0;
}
void glGetShaderInfoLog(GLuint sh, GLsizei max, GLsizei *len, GLchar *log) { (void)sh; if (len) *len = 0; if (max > 0) log[0] = 0; }
void glGetShaderSource(GLuint sh, GLsizei max, GLsizei *len, GLchar *out) {
    const char *s = sh && sh < g_nsh && g_sh[sh].alive && g_sh[sh].src ? g_sh[sh].src : "";
    GLsizei n = (GLsizei)strlen(s);
    if (n >= max) n = max > 0 ? max - 1 : 0;
    if (max > 0) { memcpy(out, s, (size_t)n); out[n] = 0; }
    if (len) *len = n;
}
void glDeleteShader(GLuint sh) { if (sh && sh < g_nsh && g_sh[sh].alive) { free(g_sh[sh].src); g_sh[sh].src = NULL; g_sh[sh].alive = 0; } }

GLuint glCreateProgram(void) { return prog_new(); }
GLboolean glIsProgram(GLuint p) { return prog_of(p) != NULL; }
void glDeleteProgram(GLuint p) { if (prog_of(p)) { g_prog[p].alive = 0; if (b_prog == p) b_prog = 0; } }
void glAttachShader(GLuint p, GLuint sh) {
    Prog *pg = prog_of(p);
    if (!pg || !sh || sh >= g_nsh || !g_sh[sh].alive) { glerror(GL_INVALID_VALUE); return; }
    if (g_sh[sh].type == GL_VERTEX_SHADER) pg->vs_sh = sh; else pg->fs_sh = sh;
}
static char g_bindname[64][8][16];   /* por programa: o nome ligado a cada localizacao de atributo */
void glBindAttribLocation(GLuint p, GLuint idx, const GLchar *name) {
    if (p < 64 && idx < 8) snprintf(g_bindname[p][idx], 16, "%s", name);
}

/* o corpo de um shader: o texto a partir da primeira linha que nao comeca com '#' (as linhas de prefixo: #define, #extension). Igual a tools/gen_glsl_ids.py */
static const char *body_of(const char *src) {
    const char *p = src;
    for (;;) {
        const char *e = strchr(p, '\n');
        const char *q = p;
        while (*q == ' ' || *q == '\t') q++;
        if ((*q == '#' || *q == '\n' || *q == '\r' || *q == 0) && e) { p = e + 1; continue; }
        return p;
    }
}
static int is_idc(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }
/* FNV-1a 64 do texto sem as palavras lowp/mediump/highp (igual ao norm() de tools/gen_glsl_ids.py) */
static uint64_t fnv(const char *s) {
    uint64_t h = 1469598103934665603ull;
    static const char *const skip[3] = {"lowp", "mediump", "highp"};
    for (const char *p = s; *p; p++) {
        if (!is_idc(p == s ? ' ' : p[-1])) {
            int sk = 0;
            for (int i = 0; i < 3 && !sk; i++) {
                size_t l = strlen(skip[i]);
                if (!strncmp(p, skip[i], l) && !is_idc(p[l])) { p += l - 1; sk = 1; }
            }
            if (sk) continue;
        }
        h = (h ^ (uint8_t)*p) * 1099511628211ull;
    }
    return h;
}
static int kind_of(const char *src) {
    uint64_t h = fnv(body_of(src));
    for (unsigned i = 0; i < sizeof vkgl_glsl_ids / sizeof vkgl_glsl_ids[0]; i++)
        if (vkgl_glsl_ids[i].hash == h) return vkgl_glsl_ids[i].kind;
    return -1;
}
/* valor de "#define NOME v" no prefixo; def se nao houver */
static double def_of(const char *src, const char *name, double def) {
    const char *end = body_of(src);
    size_t nl = strlen(name);
    for (const char *p = src; p < end;) {
        const char *e = strchr(p, '\n');
        if (!e) break;
        if (!strncmp(p, "#define ", 8) && !strncmp(p + 8, name, nl) && p[8 + nl] == ' ') return atof(p + 9 + nl);
        p = e + 1;
    }
    return def;
}
static uint32_t fbits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

void glLinkProgram(GLuint p) {
    Prog *pg = prog_of(p);
    if (!pg) { glerror(GL_INVALID_VALUE); return; }
    pg->linked = 1;
    pg->ok = 0;
    if (!pg->vs_sh || !pg->fs_sh || !g_sh[pg->vs_sh].src || !g_sh[pg->fs_sh].src) { fail("programa sem shader"); return; }
    const char *vsrc = g_sh[pg->vs_sh].src, *fsrc = g_sh[pg->fs_sh].src;
    int vk = kind_of(vsrc), fk = kind_of(fsrc);
    if (vk < 0 || fk < 0) {
        fail("shader desconhecido (%s): o texto GLSL do jogo mudou; rode tools/extract_gs_glsl.py e tools/gen_glsl_ids.py e porte a mudanca para o GLSL 450", vk < 0 ? "vertex" : "fragment");
        return;
    }
    int vs_ok = vk == VKGL_VS_GENERAL || vk == VKGL_VS_NAT || vk == VKGL_VS_BLIT, fs_ok = fk >= VKGL_FS_VAR;
    int blit_fs = fk >= VKGL_FS_BLIT;
    if (!vs_ok || !fs_ok || (vk == VKGL_VS_BLIT) != blit_fs) { fail("combinacao de shaders invalida (%d, %d)", vk, fk); return; }
    pg->kind[0] = vk; pg->kind[1] = fk;
    /* as localizacoes de atributo que os SPIR-V esperam */
    static const char *const gen[5] = {"a_pos", "a_tc", "a_col", "a_fog", "a_box"}, *const blit[2] = {"a_pos", "a_uv"};
    int na = vk == VKGL_VS_GENERAL ? 5 : vk == VKGL_VS_NAT ? 3 : 2;
    for (int i = 0; i < na; i++) {
        const char *want = vk == VKGL_VS_BLIT ? blit[i] : gen[i];
        if (p < 64 && g_bindname[p][i][0] && strcmp(g_bindname[p][i], want)) { fail("atributo %d: o jogo ligou '%s', o SPIR-V espera '%s'", i, g_bindname[p][i], want); return; }
    }
    memset(pg->vspec, 0, sizeof pg->vspec);
    memset(pg->fspec, 0, sizeof pg->fspec);
    if (vk != VKGL_VS_BLIT) {
        pg->vspec[0] = (uint32_t)def_of(vsrc, "VTEX", 0);
        pg->vspec[1] = (uint32_t)def_of(vsrc, "VFOG", 0);
        pg->vspec[2] = (uint32_t)def_of(vsrc, "VBOX", 0);
        pg->vspec[3] = vk == VKGL_VS_NAT ? (uint32_t)def_of(vsrc, "NATK", 1) : 1;
        pg->vspec[4] = fbits((float)def_of(vsrc, "ZJIT", 0));
    }
    if (fk == VKGL_FS_VAR) {
        pg->fspec[0] = (uint32_t)def_of(fsrc, "TEX", 0);
        pg->fspec[1] = (uint32_t)def_of(fsrc, "TFX", 0);
        pg->fspec[2] = (uint32_t)def_of(fsrc, "TCC", 0);
        pg->fspec[3] = (uint32_t)def_of(fsrc, "FOG", 0);
        pg->fspec[4] = (uint32_t)def_of(fsrc, "ATE", 0);
        pg->fspec[5] = (uint32_t)def_of(fsrc, "BOX", 0);
        pg->fspec[6] = (uint32_t)def_of(fsrc, "FIX", 0);
        pg->fspec[7] = (uint32_t)def_of(fsrc, "PREMUL", 0);
        pg->fspec[8] = (uint32_t)def_of(fsrc, "SHARP", 0);
        pg->fspec[9] = (uint32_t)def_of(fsrc, "MIPB", 0);
        pg->fspec[10] = fbits((float)def_of(fsrc, "MIPBIAS", -1.0));
    }
    pg->ok = 1;
}
void glGetProgramiv(GLuint p, GLenum pname, GLint *v) {
    Prog *pg = prog_of(p);
    if (pname == GL_LINK_STATUS) *v = pg && pg->linked && pg->ok;
    else *v = 0;
}
void glGetProgramInfoLog(GLuint p, GLsizei max, GLsizei *len, GLchar *log) {
    (void)p;
    const char *m = g_failed ? g_err : "";
    GLsizei n = (GLsizei)strlen(m);
    if (n >= max) n = max > 0 ? max - 1 : 0;
    if (max > 0) { memcpy(log, m, (size_t)n); log[n] = 0; }
    if (len) *len = n;
}
void glUseProgram(GLuint p) { b_prog = p; }
GLint glGetUniformLocation(GLuint p, const GLchar *name) {
    (void)p;
    for (int i = 0; i < VKGS_NSLOTS; i++) if (!strcmp(vkgs_slot_defs[i].name, name)) return i;
    return -1;
}
static void uni(GLint loc, int n, float a, float b, float c, float d) {
    Prog *pg = prog_of(b_prog);
    if (!pg || loc < 0 || loc >= VKGS_NSLOTS) return;
    float *s = pg->s[loc];
    s[0] = a;
    if (n > 1) s[1] = b;
    if (n > 2) s[2] = c;
    if (n > 3) s[3] = d;
}
void glUniform1f(GLint l, GLfloat a) { uni(l, 1, a, 0, 0, 0); }
void glUniform1i(GLint l, GLint a) { uni(l, 1, (float)a, 0, 0, 0); }
void glUniform2f(GLint l, GLfloat a, GLfloat b) { uni(l, 2, a, b, 0, 0); }
void glUniform3f(GLint l, GLfloat a, GLfloat b, GLfloat c) { uni(l, 3, a, b, c, 0); }
void glUniform4f(GLint l, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { uni(l, 4, a, b, c, d); }

/* ---------------------------------------------------------------- inicio, fim e as costuras de plataforma */
static VkCommandPool g_pool;
static Page *g_zero_page;

static void cache_create(void);
int vkgl_init_headless(VkcCtx *c, int w, int h) {
    C = c;
    cache_create();
    g_failed = 0;
    g_err[0] = 0;
    VkCommandPoolCreateInfo pi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, c->qfam};
    if (c->f.vkCreateCommandPool(c->dev, &pi, NULL, &g_pool) != VK_SUCCESS) { fail("vkCreateCommandPool"); return -1; }
    for (int i = 0; i < NSUB; i++) {
        VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, g_pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 2};
        VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, NULL, 0};
        if (c->f.vkAllocateCommandBuffers(c->dev, &ai, g_sub[i].cb) != VK_SUCCESS || c->f.vkCreateFence(c->dev, &fi, NULL, &g_sub[i].fence) != VK_SUCCESS) { fail("comandos/fence"); return -1; }
    }
    VkDescriptorSetLayoutBinding b0 = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL};
    VkDescriptorSetLayoutBinding b1 = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, NULL};
    VkDescriptorSetLayoutCreateInfo di = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, 0, 1, &b0};
    if (c->f.vkCreateDescriptorSetLayout(c->dev, &di, NULL, &g_dsl_tex) != VK_SUCCESS) { fail("dsl tex"); return -1; }
    di.pBindings = &b1;
    if (c->f.vkCreateDescriptorSetLayout(c->dev, &di, NULL, &g_dsl_ubo) != VK_SUCCESS) { fail("dsl ubo"); return -1; }
    VkDescriptorSetLayout ls[2] = {g_dsl_tex, g_dsl_ubo};
    VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0, 2, ls, 0, NULL};
    if (c->f.vkCreatePipelineLayout(c->dev, &li, NULL, &g_layout) != VK_SUCCESS) { fail("pipeline layout"); return -1; }
    /* formato de profundidade: o de ponto flutuante (como o modo IW_DEPTH_F32 do jogo), senao D24S8, senao D16 */
    static const VkFormat cand[3] = {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D16_UNORM};
    g_depth_fmt = VK_FORMAT_UNDEFINED;
    for (int i = 0; i < 3 && g_depth_fmt == VK_FORMAT_UNDEFINED; i++) {
        VkFormatProperties fp;
        c->f.vkGetPhysicalDeviceFormatProperties(c->pd, cand[i], &fp);
        if (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) g_depth_fmt = cand[i];
    }
    if (g_depth_fmt == VK_FORMAT_UNDEFINED) { fail("sem formato de profundidade"); return -1; }
    g_depth_aspect = VK_IMAGE_ASPECT_DEPTH_BIT | (g_depth_fmt == VK_FORMAT_D24_UNORM_S8_UINT ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
    g_zero_page = page_new(4096);
    if (!g_zero_page) { fail("pagina zero"); return -1; }
    float z4[4] = {0, 0, 0, 1};
    memcpy(g_zero_page->b.map, z4, 16);
    g_zero_attr = (Reg){g_zero_page->b.buf, 0, g_zero_page->b.map, g_zero_page, 16};
    g_white = img_new(1, 1, 1, VK_FORMAT_R8G8B8A8_UNORM, TEX_USAGE, VK_IMAGE_ASPECT_COLOR_BIT);
    g_default_fb = img_new((uint32_t)w, (uint32_t)h, 1, VK_FORMAT_R8G8B8A8_UNORM, TEX_USAGE, VK_IMAGE_ASPECT_COLOR_BIT);
    if (!g_white || !g_default_fb) return -1;
    static const uint8_t white[4] = {255, 255, 255, 255};
    img_upload(g_white, 0, 0, 1, 1, white);
    img_to(cb_get(0), g_default_fb, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    g_screen_w = w; g_screen_h = h;
    g_vp[2] = w; g_vp[3] = h;
    return g_failed ? -1 : 0;
}

void vkgl_shutdown(void) {
    if (!C) return;
    submit(1);
    for (int i = 0; i < NSUB; i++) sub_wait(&g_sub[i]);
    C->f.vkDeviceWaitIdle(C->dev);
    C = NULL;   /* o resto (objetos Vulkan) morre com o dispositivo do vkcore */
}

/* ---------------------------------------------------------------- cache de pipelines */
void vkgl_set_cache(const char *path) { snprintf(g_pcache_path, sizeof g_pcache_path, "%s", path ? path : ""); }

static void cache_create(void) {
    void *data = NULL;
    long n = 0;
    FILE *f = g_pcache_path[0] ? fopen(g_pcache_path, "rb") : NULL;
    if (f) {
        fseek(f, 0, SEEK_END);
        n = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (n > 0 && n < (32 << 20)) data = malloc((size_t)n);
        if (!data || fread(data, 1, (size_t)n, f) != (size_t)n) n = 0;
        fclose(f);
    }
    /* dados de outro driver sao recusados pelo proprio driver (cabecalho do cache) */
    VkPipelineCacheCreateInfo ci = {VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO, NULL, 0, (size_t)n, data};
    if (C->f.vkCreatePipelineCache(C->dev, &ci, NULL, &g_pcache) != VK_SUCCESS) g_pcache = VK_NULL_HANDLE;
    free(data);
}

void vkgl_save_cache(void) {
    unsigned pipes, subs, passes;
    vkgl_stats(&pipes, &subs, &passes);
    if (!C || !g_pcache || !g_pcache_path[0] || pipes == g_pcache_saved) return;
    size_t n = 0;
    if (C->f.vkGetPipelineCacheData(C->dev, g_pcache, &n, NULL) != VK_SUCCESS || !n || n > (32u << 20)) return;
    void *data = malloc(n);
    if (data && C->f.vkGetPipelineCacheData(C->dev, g_pcache, &n, data) == VK_SUCCESS) {
        char tmp[640];
        snprintf(tmp, sizeof tmp, "%s.tmp", g_pcache_path);
        FILE *f = fopen(tmp, "wb");
        if (f) {
            size_t w = fwrite(data, 1, n, f);
            if (fclose(f) == 0 && w == n && rename(tmp, g_pcache_path) == 0) g_pcache_saved = pipes;
        }
    }
    free(data);
}

/* ---------------------------------------------------------------- apresentacao */
/* O framebuffer 0 continua sendo a imagem fora da tela (tamanho pedido pelo jogo), com as linhas na ordem do GL (linha 0 = embaixo).
   Apresentar = copiar essa imagem, de cabeca para baixo e esticada se preciso, para a imagem do swapchain. */
#define MAX_SWAP 8
static VkcSwapchain g_swap;
static VkSemaphore g_acq[NSUB], g_done[MAX_SWAP];

void vkgl_swap_destroy(void) {
    if (!C) return;
    submit(1);
    C->f.vkDeviceWaitIdle(C->dev);
    for (int i = 0; i < NSUB; i++) if (g_acq[i]) { C->f.vkDestroySemaphore(C->dev, g_acq[i], NULL); g_acq[i] = VK_NULL_HANDLE; }
    for (int i = 0; i < MAX_SWAP; i++) if (g_done[i]) { C->f.vkDestroySemaphore(C->dev, g_done[i], NULL); g_done[i] = VK_NULL_HANDLE; }
    vkc_swapchain_destroy(C, &g_swap);
}

int vkgl_swap_create(void) {
    if (!C || !C->surface) return -1;
    vkgl_swap_destroy();
    if (vkc_swapchain_create(C, &g_swap, (uint32_t)g_screen_w, (uint32_t)g_screen_h) != 0) return -1;
    VkFormatProperties fp;
    C->f.vkGetPhysicalDeviceFormatProperties(C->pd, g_swap.fmt, &fp);
    if (!(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT) || g_swap.count > MAX_SWAP) {
        vkc_logf(C, "swapchain nao serve (formato %d, %u imagens)", (int)g_swap.fmt, g_swap.count);
        vkc_swapchain_destroy(C, &g_swap);
        return -1;
    }
    VkSemaphoreCreateInfo si = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, NULL, 0};
    for (int i = 0; i < NSUB; i++) if (C->f.vkCreateSemaphore(C->dev, &si, NULL, &g_acq[i]) != VK_SUCCESS) return -1;
    for (uint32_t i = 0; i < g_swap.count; i++) if (C->f.vkCreateSemaphore(C->dev, &si, NULL, &g_done[i]) != VK_SUCCESS) return -1;
    vkc_logf(C, "swapchain: %ux%u, formato %d, %u imagens", g_swap.ext.width, g_swap.ext.height, (int)g_swap.fmt, g_swap.count);
    return 0;
}

/* grava em cb a copia do framebuffer 0 para dst (dw x dh, deixada em final) */
static void record_screen_blit(VkCommandBuffer cb, VkImage dst, uint32_t dw, uint32_t dh, VkImageLayout final) {
    img_to(cb, g_default_fb, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkImageMemoryBarrier b;
    memset(&b, 0, sizeof b);
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = dst;
    b.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    C->f.vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &b);
    VkImageBlit bl;
    memset(&bl, 0, sizeof bl);
    bl.srcSubresource = bl.dstSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    bl.srcOffsets[1] = (VkOffset3D){g_screen_w, g_screen_h, 1};
    bl.dstOffsets[0] = (VkOffset3D){0, (int32_t)dh, 0};
    bl.dstOffsets[1] = (VkOffset3D){(int32_t)dw, 0, 1};
    int same = dw == (uint32_t)g_screen_w && dh == (uint32_t)g_screen_h;
    C->f.vkCmdBlitImage(cb, g_default_fb->im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl,
                        same ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask = 0;
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.newLayout = final;
    C->f.vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, NULL, 0, NULL, 1, &b);
    img_to(cb, g_default_fb, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

int vkgl_swap_present(void) {
    if (!C || g_failed) return VKGL_PRESENT_ERROR;
    submit(0);   /* os desenhos do quadro */
    if (!g_swap.sc) return VKGL_PRESENT_STALE;
    uint32_t idx = 0;
    VkSemaphore acq = g_acq[g_cur];
    VkResult r = C->f.vkAcquireNextImageKHR(C->dev, g_swap.sc, 1000000000ull, acq, VK_NULL_HANDLE, &idx);
    if (r == VK_TIMEOUT || r == VK_NOT_READY) return VKGL_PRESENT_OK;   /* quadro pulado */
    if (r == VK_ERROR_OUT_OF_DATE_KHR) return VKGL_PRESENT_STALE;
    if (r == VK_ERROR_SURFACE_LOST_KHR) return VKGL_PRESENT_LOST;
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) { fail("vkAcquireNextImageKHR: %d", (int)r); return VKGL_PRESENT_ERROR; }
    if (idx >= g_swap.count) { fail("imagem %u fora do swapchain", idx); return VKGL_PRESENT_ERROR; }
    record_screen_blit(cb_get(1), g_swap.images[idx], g_swap.ext.width, g_swap.ext.height, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    g_wait_sem = acq;
    g_signal_sem = g_done[idx];
    submit(0);
    g_wait_sem = g_signal_sem = VK_NULL_HANDLE;
    if (g_failed) return VKGL_PRESENT_ERROR;
    VkPresentInfoKHR pi;
    memset(&pi, 0, sizeof pi);
    pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &g_done[idx];
    pi.swapchainCount = 1;
    pi.pSwapchains = &g_swap.sc;
    pi.pImageIndices = &idx;
    r = C->f.vkQueuePresentKHR(C->queue, &pi);
    /* SUBOPTIMAL: no Android e o normal quando a tela esta girada (a composicao gira); a imagem aparece */
    if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) return VKGL_PRESENT_OK;
    if (r == VK_ERROR_OUT_OF_DATE_KHR) return VKGL_PRESENT_STALE;
    if (r == VK_ERROR_SURFACE_LOST_KHR) return VKGL_PRESENT_LOST;
    fail("vkQueuePresentKHR: %d", (int)r);
    return VKGL_PRESENT_ERROR;
}

/* (testes) a mesma copia da apresentacao, para uma imagem BGRA fora da tela de dw x dh, lida de volta */
int vkgl_debug_screen(void *out, int dw, int dh) {
    if (!C || g_failed) return -1;
    submit(0);
    Img *t = img_new((uint32_t)dw, (uint32_t)dh, 1, VK_FORMAT_B8G8R8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    Reg r = reg_alloc((size_t)dw * dh * 4, 4);
    if (!t || !r.ptr) return -1;
    VkCommandBuffer cb = cb_get(1);
    record_screen_blit(cb, t->im, (uint32_t)dw, (uint32_t)dh, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy rg;
    memset(&rg, 0, sizeof rg);
    rg.bufferOffset = r.off;
    rg.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    rg.imageExtent = (VkExtent3D){(uint32_t)dw, (uint32_t)dh, 1};
    C->f.vkCmdCopyImageToBuffer(cb, t->im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, r.buf, 1, &rg);
    defer_img(t);
    uint8_t *src = r.ptr;
    submit(1);
    memcpy(out, src, (size_t)dw * dh * 4);
    return 0;
}

#ifndef VKGL_HOST   /* com VKGL_HOST, vkhost.c traz a janela de verdade */
int vkgl_plat_gl_init(void) { return 0; }
void vkgl_plat_gl_present(int w, int h) { (void)w; (void)h; if (!g_failed) submit(0); }
#endif
void vkgl_plat_gl_screen(int *w, int *h) { *w = g_screen_w; *h = g_screen_h; }
static void clip_control(GLenum origin, GLenum depth) {
    if (origin != 0x8CA1 /* GL_LOWER_LEFT_EXT */) { fail("glClipControl: so LOWER_LEFT"); return; }
    g_zto = depth == 0x935F /* GL_ZERO_TO_ONE_EXT */;
}
void *vkgl_plat_gl_proc(const char *name) {
    if (!strcmp(name, "glClipControlEXT")) return (void *)clip_control;
    return NULL;
}
