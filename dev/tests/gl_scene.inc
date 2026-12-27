/* gl_scene.inc - cenas de teste escritas SO com chamadas OpenGL ES, compiladas duas vezes (gl_diff.c): contra o GL de verdade e contra a vkgl.
 * Quem inclui define SCENE_FN (nome da funcao) e, para a vkgl, SCENE_VK (e inclui vkgl_rename.h antes). Cada cena devolve os pixels finais
 * do "framebuffer padrao" (64x64 RGBA) e, se pedido, de um segundo alvo. O gerador aleatorio e local: as duas versoes veem a mesma sequencia. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define SW 64
#define SH 64

static uint32_t R_s;
static uint32_t rnd32(void) { R_s ^= R_s << 13; R_s ^= R_s >> 17; R_s ^= R_s << 5; return R_s; }
static float rf(float a, float b) { return a + (b - a) * ((rnd32() >> 8) / 16777216.0f); }
static int ri(int n) { return (int)(rnd32() % (uint32_t)n); }

typedef struct { float x, y, z, s, t, q; uint8_t r, g, b, a, f, p0, p1, p2; float box[4]; } VertV;
typedef struct { float x, y, z, w, s, t, q; uint8_t r, g, b, a, f, pad[3]; } VertHV;
typedef struct { float pos[4], col[4], tc[4]; } VertNV;

static const char *T_VS, *T_VSN, *T_FS, *T_FSU, *T_BVS, *T_CFS;   /* textos do GLSL do jogo (k_vs, k_vs_nat, k_fs_var, k_fs, k_blit_vs, k_copy_fs) */
void SCENE_SET_TEXTS(const char *vs, const char *vsn, const char *fs, const char *fsu, const char *bvs, const char *cfs) { T_VS = vs; T_VSN = vsn; T_FS = fs; T_FSU = fsu; T_BVS = bvs; T_CFS = cfs; }

/* fb 0 do jogo = um FBO escondido no GL de verdade (a vkgl tem o seu proprio) */
#ifndef SCENE_VK
static GLuint hidden_fb;
static GLuint hidden_tex;
static void wrap_bind(GLenum t, GLuint id) { glBindFramebuffer(t, id ? id : hidden_fb); }
#define glBindFramebuffer(t, id) wrap_bind(t, id)
#endif

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { fprintf(stderr, "compilacao falhou\n"); exit(2); }
    return s;
}
static GLuint mkprog(const char *vsdefs, const char *vs, const char *fsdefs, const char *fs, int nattr, const char *const *names) {
    char *a = malloc(strlen(vsdefs) + strlen(vs) + 2), *b = malloc(strlen(fsdefs) + strlen(fs) + 2);
    sprintf(a, "%s%s", vsdefs, vs); sprintf(b, "%s%s", fsdefs, fs);
    GLuint p = glCreateProgram(), v = compile(GL_VERTEX_SHADER, a), f = compile(GL_FRAGMENT_SHADER, b);
    glAttachShader(p, v); glAttachShader(p, f);
    for (int i = 0; i < nattr; i++) glBindAttribLocation(p, i, names[i]);
    glLinkProgram(p);
    GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[512] = ""; glGetProgramInfoLog(p, sizeof log, NULL, log); fprintf(stderr, "link falhou: %s\n", log); exit(2); }
    free(a); free(b);
    return p;
}
static const char *const GEN_NAMES[5] = {"a_pos", "a_tc", "a_col", "a_fog", "a_box"};
static const char *const BLIT_NAMES[2] = {"a_pos", "a_uv"};

static void setu(GLuint p, const char *n, int c, const float *v) {
    GLint l = glGetUniformLocation(p, n);
    if (l < 0) return;
    if (c == 1) glUniform1f(l, v[0]); else if (c == 2) glUniform2f(l, v[0], v[1]); else if (c == 3) glUniform3f(l, v[0], v[1], v[2]); else glUniform4f(l, v[0], v[1], v[2], v[3]);
}

typedef struct { GLuint tex, fbo, rb; int w, h; } Target;
static Target mktarget(int w, int h, int depth) {
    Target t = {0, 0, 0, w, h};
    glGenTextures(1, &t.tex);
    glBindTexture(GL_TEXTURE_2D, t.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &t.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
    if (depth) {
        glGenRenderbuffers(1, &t.rb);
        glBindRenderbuffer(GL_RENDERBUFFER, t.rb);
        glRenderbufferStorage(GL_RENDERBUFFER, 0x81A6 /* DEPTH_COMPONENT24_OES */, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, t.rb);
    }
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { fprintf(stderr, "FBO incompleto\n"); exit(2); }
    return t;
}

static void scene_init_state(void) {
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST);
    glColorMask(1, 1, 1, 1); glDepthMask(1); glDepthFunc(GL_LESS); glBlendFunc(GL_ONE, GL_ZERO);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    glFrontFace(GL_CCW); glCullFace(GL_BACK);
    glClearColor(0.1f, 0.2f, 0.3f, 0.4f); glClearDepthf(1.0f);
}

static uint8_t mipdata[8][32 * 32 * 4];
static GLuint mk_texture(int mips, int linear, uint32_t seed) {
    uint32_t sv = R_s; R_s = seed | 1;
    for (int i = 0; i < 32 * 32 * 4; i++) mipdata[0][i] = (uint8_t)rnd32();
    R_s = sv;
    GLuint t; glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 32, 32, 0, GL_RGBA, GL_UNSIGNED_BYTE, mipdata[0]);
    if (mips) glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? (linear ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST) : (linear ? GL_LINEAR : GL_NEAREST));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

/* um desenho "do jogo": V (HV/NV sorteado), shader de variante, estado atual do GL; vertices em VBO novo */
typedef struct { int vfmt, natk, tex, tfx, tcc, fog, ate, box, fix, premul, sharp, mipb; float mipbias; int hv; } K;
static GLuint prog_for(const K *k) {
    char vd[256], fd[512];
    int vbox = k->tex && (k->box == 0 || k->box == 1);
    if (k->vfmt == 2) snprintf(vd, sizeof vd, "#define VTEX %d\n#define VFOG %d\n#define VBOX %d\n#define NATK %d\n", k->tex, k->fog, vbox, k->natk);
    else snprintf(vd, sizeof vd, "#define VTEX %d\n#define VFOG %d\n#define VBOX %d\n", k->tex, k->fog, vbox);
    snprintf(fd, sizeof fd, "%s#define TEX %d\n#define TFX %d\n#define TCC %d\n#define FOG %d\n#define ATE %d\n#define BOX %d\n#define HALF 0\n#define FIX %d\n#define PREMUL %d\n#define SHARP %d\n#define MIPB %d\n#define MIPBIAS %.2f\n",
             k->sharp ? "#extension GL_OES_standard_derivatives : enable\n" : "", k->tex, k->tfx, k->tcc, k->fog, k->ate, k->box, k->fix, k->premul, k->sharp, k->mipb, k->mipbias);
    return mkprog(vd, k->vfmt == 2 ? T_VSN : T_VS, fd, T_FS, k->vfmt == 2 ? 3 : 5, GEN_NAMES);
}

static void random_key(K *k) {
    memset(k, 0, sizeof *k);
    k->vfmt = ri(3); k->natk = k->vfmt == 2 ? 1 + ri(8) : 0;
    k->tex = ri(4) != 0; k->tfx = ri(4); k->tcc = ri(2); k->fog = ri(2); k->ate = ri(2); k->box = ri(4); k->fix = ri(2); k->premul = ri(2);
    k->sharp = k->box == 1 && ri(2); k->mipb = k->box == 2 && ri(2); k->mipbias = k->mipb ? (float)(ri(7) - 3) * 0.5f : 0.0f;
    if (k->mipb && k->mipbias == 0.0f) k->mipbias = -1.0f;
    k->hv = k->vfmt == 1 ? 1 + ri(2) : 0;
    if (k->vfmt == 2 && ri(3) == 0) k->hv = 1 + ri(2);
    if (k->ate && k->tex && k->tcc) k->ate = 0;   /* classe aberta do teste de shaders (alfa da textura no teste de alfa) */
}

/* desenha 2 triangulos com a chave k; z em [zlo, zhi]; cor de vertice opaca se opaque */
static int g_zdirect;
static void draw_key(const K *k, GLuint prog, GLuint tex, float zlo, float zhi, int cw) {
    float vtx[6][4];
    static const int ci[6] = {0, 1, 2, 2, 1, 3};
    for (int i = 0; i < 6; i++) {
        int c = ci[i];
        float bx = (c & 1) ? 56.0f : 6.0f, by = (c & 2) ? 56.0f : 6.0f;
        vtx[i][0] = bx + rf(-4, 4); vtx[i][1] = by + rf(-4, 4); vtx[i][2] = rf(zlo, zhi);
        vtx[i][3] = k->hv ? rf(0.6f, 1.8f) : 1.0f;
    }
    if (cw) { for (int j = 0; j < 4; j++) { float t = vtx[1][j]; vtx[1][j] = vtx[2][j]; vtx[2][j] = t; t = vtx[4][j]; vtx[4][j] = vtx[5][j]; vtx[5][j] = t; } }
    uint8_t buf[48 * 6]; memset(buf, 0, sizeof buf);
    uint8_t box_on = ri(3) ? 255 : 0;
    float bx0 = rf(0.05f, 0.4f), bx1 = rf(0.6f, 0.95f), by0 = rf(0.05f, 0.4f), by1 = rf(0.6f, 0.95f);
    for (int i = 0; i < 6; i++) {
        float s = rf(0, 1), t = rf(0, 1), q = k->box == 2 ? rf(0.6f, 1.8f) : 1.0f;
        if (k->box == 2) { s *= q; t *= q; }
        uint8_t r = (uint8_t)rnd32(), g = (uint8_t)rnd32(), b = (uint8_t)rnd32(), a = (uint8_t)rnd32(), f = (uint8_t)rnd32();
        float w = vtx[i][3];
        if (k->vfmt == 0) {
            VertV *p = (VertV *)buf + i;
            p->x = vtx[i][0]; p->y = vtx[i][1]; p->z = vtx[i][2]; p->s = s; p->t = t; p->q = q; p->r = r; p->g = g; p->b = b; p->a = a; p->f = f; p->p0 = box_on;
            p->box[0] = bx0; p->box[1] = by0; p->box[2] = bx1; p->box[3] = by1;
        } else if (k->vfmt == 1) {
            VertHV *p = (VertHV *)buf + i;
            p->x = vtx[i][0] * w; p->y = vtx[i][1] * w; p->z = vtx[i][2] * w; p->w = w; p->s = s; p->t = t; p->q = q; p->r = r; p->g = g; p->b = b; p->a = a; p->f = f;
        } else {
            VertNV *p = (VertNV *)buf + i;
            int n4 = k->natk == 4;
            p->pos[0] = n4 ? vtx[i][0] : vtx[i][0] * w; p->pos[1] = n4 ? vtx[i][1] : vtx[i][1] * w; p->pos[2] = vtx[i][2] * w; p->pos[3] = w;
            for (int c = 0; c < 4; c++) p->col[c] = (k->natk == 3 || k->natk == 6 || k->natk == 7) ? rf(0, 255) : rf(0, 1);
            p->tc[0] = s; p->tc[1] = t; p->tc[2] = ri(4) ? q : 0.0f; p->tc[3] = 0;
        }
    }
    glUseProgram(prog);
    float xy[2] = {2.0f / SW, 2.0f / SH}, ofs[4] = {0, 0, 2.0f, 1.0f}, cm[4], fog[4], ts[3], atv[3], fix, tsz[2] = {32, 32}, hv = (float)k->hv;
    if (g_zdirect) { ofs[2] = 1.0f; ofs[3] = 0.0f; }   /* z/w = a profundidade em [0, 1], como o jogo com GL_EXT_clip_control */
    for (int i = 0; i < 4; i++) { cm[i] = ri(3) ? 1.0f : rf(0.4f, 1.6f); fog[i] = rf(0, 1); }
    ts[0] = ri(3) ? 1.0f : rf(0.5f, 1.0f); ts[1] = ri(3) ? 1.0f : rf(0.5f, 1.0f); ts[2] = ri(3) ? 0.0f : rf(-0.2f, 0.2f);
    atv[0] = rf(0, 120); atv[1] = atv[0] + rf(5, 150); atv[2] = ri(2) ? 1.0f : -1.0f; fix = rf(0, 1);
    setu(prog, "u_xy", 2, xy); setu(prog, "u_ofs", 4, ofs); setu(prog, "u_cmul", 4, cm); setu(prog, "u_hv", 1, &hv); setu(prog, "u_tscale", 3, ts);
    setu(prog, "u_atv", 3, atv); setu(prog, "u_fix", 1, &fix); setu(prog, "u_fog", 4, fog); setu(prog, "u_tsz", 2, tsz);
    float m[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}, nc[4], l[4][4], nk[2] = {rf(0.5f, 2.0f), rf(0, 1)}, nfog = rf(0, 1);
    for (int i = 0; i < 4; i++) { nc[i] = ri(2) ? 1.0f : rf(0.5f, 1.5f); for (int j = 0; j < 4; j++) l[i][j] = rf(-1, 1); }
    if (k->natk == 8) { memset(l, 0, sizeof l); l[0][0] = l[1][1] = 1.0f / 64.0f; l[3][2] = 1.0f; }
    if (k->natk == 6) { l[0][0] = 255; l[0][1] = 0; l[0][2] = rf(20, 80); l[0][3] = rf(1.5f, 3.0f); }
    if (k->natk == 5) nk[0] = rf(0, 3);
    setu(prog, "u_m0", 4, m[0]); setu(prog, "u_m1", 4, m[1]); setu(prog, "u_m2", 4, m[2]); setu(prog, "u_m3", 4, m[3]); setu(prog, "u_nc", 4, nc);
    setu(prog, "u_l0", 4, l[0]); setu(prog, "u_l1", 4, l[1]); setu(prog, "u_l2", 4, l[2]); setu(prog, "u_l3", 4, l[3]); setu(prog, "u_nk", 2, nk); setu(prog, "u_nfog", 1, &nfog);
    if (k->tex) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex); }
    GLuint vbo; glGenBuffers(1, &vbo); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    int stride = k->vfmt == 1 ? 36 : 48;
    glBufferData(GL_ARRAY_BUFFER, stride * 6, buf, GL_STATIC_DRAW);
    for (int i = 0; i < 5; i++) glEnableVertexAttribArray(i);
    if (k->vfmt == 2) {
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 48, (void *)0); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 48, (void *)32);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 48, (void *)16); glDisableVertexAttribArray(3); glDisableVertexAttribArray(4);
    } else if (k->vfmt == 1) {
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 36, (void *)0); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 36, (void *)16);
        glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, 36, (void *)28); glVertexAttribPointer(3, 1, GL_UNSIGNED_BYTE, GL_TRUE, 36, (void *)32);
        glDisableVertexAttribArray(4);
    } else {
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 48, (void *)0); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 48, (void *)12);
        glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, 48, (void *)24); glVertexAttribPointer(3, 2, GL_UNSIGNED_BYTE, GL_TRUE, 48, (void *)28);
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, 48, (void *)32);
    }
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glDeleteBuffers(1, &vbo);
}

#define MAXP 64
typedef struct { K k; GLuint p; } PC;
static PC pcache[MAXP];
static int npc;
static GLuint prog_cached(const K *k) {
    for (int i = 0; i < npc; i++) if (!memcmp(&pcache[i].k, k, sizeof *k)) return pcache[i].p;
    if (npc == MAXP) { fprintf(stderr, "cache de programas cheio\n"); exit(2); }
    memcpy(&pcache[npc].k, k, sizeof *k);
    return pcache[npc++].p = prog_for(k);
}

static void read_fb(GLuint fbo, uint8_t *out, int w, int h) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, out);
}

static void blit_screen(GLuint tex) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, SW, SH);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glColorMask(1, 1, 1, 1);
    GLuint bp = mkprog("", T_BVS, "", T_CFS, 2, BLIT_NAMES);
    glUseProgram(bp);
    float q[6][4] = {{-1, -1, 0, 0}, {1, -1, 1, 0}, {-1, 1, 0, 1}, {-1, 1, 0, 1}, {1, -1, 1, 0}, {1, 1, 1, 1}};
    GLuint vb; glGenBuffers(1, &vb); glBindBuffer(GL_ARRAY_BUFFER, vb); glBufferData(GL_ARRAY_BUFFER, sizeof q, q, GL_STATIC_DRAW);
    for (int i = 0; i < 5; i++) glDisableVertexAttribArray(i);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, (void *)0); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, (void *)8);
    glBindTexture(GL_TEXTURE_2D, tex);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}
#ifdef SCENE_VK
#define PROC(n) plat_gl_proc(n)
#else
#define PROC(n) ((void *)eglGetProcAddress(n))
#endif

/* ---- as cenas ---- */
void SCENE_FN(int sc, uint32_t seed, uint8_t *out0, uint8_t *out1) {
    R_s = seed | 1;
    npc = 0;
    scene_init_state();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, SW, SH);
    glClear(GL_COLOR_BUFFER_BIT);
    if (sc == 0) {   /* variantes de shader, VBOs, texturas com mipmaps */
        GLuint tex[4] = {mk_texture(0, 0, seed + 1), mk_texture(1, 0, seed + 2), mk_texture(0, 1, seed + 3), mk_texture(1, 1, seed + 4)};
        for (int i = 0; i < 14; i++) {
            K k; random_key(&k);
            int ti = ri(4);
            draw_key(&k, prog_cached(&k), tex[ti], 0.1f, 0.9f, 0);
        }
    } else if (sc == 1) {   /* profundidade, mistura, mascara de cor, culling, tesoura (programa geral) */
        Target dt = mktarget(SW, SH, 1);
        glBindFramebuffer(GL_FRAMEBUFFER, dt.fbo);
        glViewport(0, 0, SW, SH);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        static const GLenum fac[8] = {GL_ZERO, GL_ONE, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_DST_COLOR, GL_SRC_COLOR};
        static const GLenum fn[8] = {GL_LESS, GL_LEQUAL, GL_GREATER, GL_GEQUAL, GL_EQUAL, GL_NOTEQUAL, GL_ALWAYS, GL_NEVER};
        for (int i = 0; i < 16; i++) {
            K k; memset(&k, 0, sizeof k); k.vfmt = ri(2); k.hv = k.vfmt;
            GLenum dfn = fn[ri(8)]; int dmk = ri(4) != 0;
            int blend = ri(2); GLenum bf0 = fac[ri(8)], bf1 = fac[ri(8)], bf2 = fac[ri(8)], bf3 = fac[ri(8)]; static const GLenum eq[3] = {GL_FUNC_ADD, GL_FUNC_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT}; GLenum e0 = eq[ri(3)], e1 = eq[ri(3)];
            int cm[4] = {ri(4) != 0, ri(4) != 0, ri(4) != 0, ri(4) != 0};
            int cull = ri(3) == 0; GLenum cf = ri(2) ? GL_BACK : GL_FRONT, ff = ri(2) ? GL_CCW : GL_CW;
            int scis = ri(3) == 0; int s0 = ri(20), s1 = ri(20), s2 = 20 + ri(40), s3 = 20 + ri(40);
            int cwtri = ri(3) == 0;
            /* experimentos: SC1_OFF=depth,blend,cmask,cull,scissor,eq (lista) desliga o recurso sem mudar a sequencia aleatoria */
            const char *off = getenv("SC1_OFF");
            #define OFF(n) (off && strstr(off, n))
            if (OFF("depth")) glDisable(GL_DEPTH_TEST); else glEnable(GL_DEPTH_TEST);
            glDepthFunc(OFF("depthfn") ? GL_LESS : dfn); glDepthMask(OFF("dmask") ? 1 : dmk);
            if (blend && !OFF("blend")) { glEnable(GL_BLEND); glBlendFuncSeparate(bf0, bf1, bf2, bf3); glBlendEquationSeparate(OFF("eq") ? GL_FUNC_ADD : e0, OFF("eq") ? GL_FUNC_ADD : e1); } else glDisable(GL_BLEND);
            if (OFF("cmask")) glColorMask(1, 1, 1, 1); else glColorMask(cm[0], cm[1], cm[2], cm[3]);
            if (cull && !OFF("cull")) { glEnable(GL_CULL_FACE); glCullFace(cf); glFrontFace(ff); } else glDisable(GL_CULL_FACE);
            if (scis && !OFF("scissor")) { glEnable(GL_SCISSOR_TEST); glScissor(s0, s1, s2, s3); } else glDisable(GL_SCISSOR_TEST);
            draw_key(&k, prog_cached(&k), 0, 0.05f, 0.95f, cwtri);
            if (ri(8) == 0) { glDisable(GL_SCISSOR_TEST); glColorMask(1, 1, 1, 1); glDepthMask(1); glClear(GL_DEPTH_BUFFER_BIT); }
        }
        glDisable(GL_SCISSOR_TEST); glColorMask(1, 1, 1, 1); glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
        read_fb(dt.fbo, out1, SW, SH);
        blit_screen(dt.tex);
    } else if (sc == 2) {   /* alvos encadeados, TexSubImage no alvo no meio, limpeza parcial, mipmap, amostrar alvo */
        Target a = mktarget(48, 48, 1), b = mktarget(SW, SH, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, a.fbo);
        glViewport(0, 0, 48, 48);
        glClearColor(0.0f, 0.5f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        K k; memset(&k, 0, sizeof k);
        for (int i = 0; i < 3; i++) { glEnable(GL_DEPTH_TEST); draw_key(&k, prog_cached(&k), 0, 0.2f, 0.8f, 0); }
        glDisable(GL_DEPTH_TEST);
        uint8_t px[16 * 12 * 4];
        for (int i = 0; i < 16 * 12 * 4; i++) px[i] = (uint8_t)rnd32();
        glBindTexture(GL_TEXTURE_2D, a.tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 10, 20, 16, 12, GL_RGBA, GL_UNSIGNED_BYTE, px);   /* pixels da CPU no meio dos desenhos */
        glEnable(GL_SCISSOR_TEST); glScissor(5, 5, 20, 20); glClearColor(1, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); glDisable(GL_SCISSOR_TEST);
        glEnable(GL_DEPTH_TEST); draw_key(&k, prog_cached(&k), 0, 0.1f, 0.5f, 0); glDisable(GL_DEPTH_TEST);
        for (int i = 0; i < 16 * 12 * 4; i++) px[i] = (uint8_t)rnd32();
        glTexSubImage2D(GL_TEXTURE_2D, 0, 30, 4, 12, 16, GL_RGBA, GL_UNSIGNED_BYTE, px);
        /* amostra o alvo A num alvo B (programa de variante com textura) e depois B na tela */
        glBindFramebuffer(GL_FRAMEBUFFER, b.fbo);
        glViewport(0, 0, SW, SH);
        glClearColor(0.2f, 0.2f, 0.2f, 1.0f); glClear(GL_COLOR_BUFFER_BIT);
        K kt = k; kt.tex = 1; kt.box = 3; kt.tfx = 0; kt.tcc = 1;
        glBindTexture(GL_TEXTURE_2D, a.tex);
        draw_key(&kt, prog_cached(&kt), a.tex, 0.3f, 0.6f, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, SW, SH);
        GLuint t4 = mk_texture(1, 1, seed + 9);   /* mipmap */
        K km = kt; km.box = 2; km.mipb = 1; km.mipbias = 1.0f;
        draw_key(&km, prog_cached(&km), t4, 0.2f, 0.4f, 0);
        read_fb(b.fbo, out1, SW, SH);
    } else if (sc == 3) {   /* buffers: SubData sobre bytes ja lidos (copia ao escrever), orfandade, varios desenhos de um buffer */
        GLuint p = mkprog("#define VTEX 0\n#define VFOG 0\n#define VBOX 0\n", T_VS, "#define TEX 0\n#define TFX 0\n#define TCC 0\n#define FOG 0\n#define ATE 0\n#define BOX 0\n#define HALF 0\n#define FIX 0\n#define PREMUL 0\n#define SHARP 0\n#define MIPB 0\n#define MIPBIAS -1.00\n", T_FS, 5, GEN_NAMES);
        glUseProgram(p);
        float xy[2] = {2.0f / SW, 2.0f / SH}, ofs[4] = {0, 0, 2.0f, 1.0f}, one[4] = {1, 1, 1, 1}, hv = 0, ts[3] = {1, 1, 0};
        setu(p, "u_xy", 2, xy); setu(p, "u_ofs", 4, ofs); setu(p, "u_cmul", 4, one); setu(p, "u_hv", 1, &hv); setu(p, "u_tscale", 3, ts);
        VertV vs[12]; memset(vs, 0, sizeof vs);
        for (int i = 0; i < 12; i++) { vs[i].x = rf(2, 62); vs[i].y = rf(2, 62); vs[i].z = 0.5f; vs[i].r = (uint8_t)rnd32(); vs[i].g = (uint8_t)rnd32(); vs[i].b = (uint8_t)rnd32(); vs[i].a = 255; }
        GLuint vbo; glGenBuffers(1, &vbo); glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof vs, vs, GL_DYNAMIC_DRAW);
        for (int i = 0; i < 5; i++) glEnableVertexAttribArray(i);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 48, (void *)0); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 48, (void *)12);
        glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, 48, (void *)24); glVertexAttribPointer(3, 2, GL_UNSIGNED_BYTE, GL_TRUE, 48, (void *)28);
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, 48, (void *)32);
        glDrawArrays(GL_TRIANGLES, 0, 6);                       /* le os 6 primeiros vertices */
        VertV nv[3]; memset(nv, 0, sizeof nv);
        for (int i = 0; i < 3; i++) { nv[i].x = rf(2, 62); nv[i].y = rf(2, 62); nv[i].z = 0.5f; nv[i].r = 255; nv[i].g = (uint8_t)rnd32(); nv[i].a = 255; }
        glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof nv, nv);     /* reescreve bytes que o desenho acima ja leu: o desenho gravado nao pode mudar */
        glDrawArrays(GL_TRIANGLES, 0, 3);
        VertV nv2[3]; memset(nv2, 0, sizeof nv2);
        for (int i = 0; i < 3; i++) { nv2[i].x = rf(2, 62); nv2[i].y = rf(2, 62); nv2[i].z = 0.5f; nv2[i].b = 255; nv2[i].g = 128; nv2[i].a = 255; }
        glBufferSubData(GL_ARRAY_BUFFER, 6 * 48, sizeof nv2, nv2);   /* bytes ainda nao lidos: escrita no lugar */
        glDrawArrays(GL_TRIANGLES, 6, 3);
        glBufferData(GL_ARRAY_BUFFER, sizeof vs, NULL, GL_DYNAMIC_DRAW);   /* orfana */
        glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof vs, vs);
        glFlush();
        glDrawArrays(GL_TRIANGLES, 3, 6);
    }
    else if (sc == 4) {   /* clip control ZERO_TO_ONE: profundidade carregada direto (z/w = d), como o jogo no PC */
        void (*cc)(GLenum, GLenum) = (void (*)(GLenum, GLenum))PROC("glClipControlEXT");
        if (!cc) { fprintf(stderr, "sem glClipControlEXT\n"); exit(2); }
        cc(0x8CA1, 0x935F);
        g_zdirect = 1;
        Target dt = mktarget(SW, SH, 1);
        glBindFramebuffer(GL_FRAMEBUFFER, dt.fbo);
        glViewport(0, 0, SW, SH);
        glClearDepthf(1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        static const GLenum fn[4] = {GL_LESS, GL_LEQUAL, GL_GREATER, GL_ALWAYS};
        for (int i = 0; i < 9; i++) {
            K k; memset(&k, 0, sizeof k); k.vfmt = ri(2); k.hv = k.vfmt;
            glDepthFunc(fn[ri(4)]);
            (void)ri(9);
            float z = 0.08f + 0.1f * (float)i;   /* um plano para cada triangulo, bem separados: com planos repetidos o desempate depende de 1 ulp (o GL de teste tem 24 bits inteiros, a vkgl 32 de ponto flutuante) */
            draw_key(&k, prog_cached(&k), 0, z, z, 0);
        }
        glDisable(GL_DEPTH_TEST);
        read_fb(dt.fbo, out1, SW, SH);
        cc(0x8CA1, 0x935E);   /* volta ao normal para as outras cenas */
        g_zdirect = 0;
        blit_screen(dt.tex);
    }
    read_fb(0, out0, SW, SH);
}
