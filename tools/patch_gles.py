#!/usr/bin/env python3
"""Ajusta, na COPIA de trabalho do runtime, o renderizador OpenGL (gpu/gs_gles.c). Idempotente.
  1) resolucao: a escala interna passa a ser uma % (25 a 400) do tamanho da imagem de saida (IW_RES_PCT);
  3) copias de pixels da CPU para alvos em outra escala (OP_COPY_TO_TARGET): tabela de colunas, linhas repetidas por memcpy, buffer reaproveitado;
  2) shaders: no Android, os programas ja ligados ficam guardados em <dados>/shaders e sao recarregados no proximo inicio
     (o Vita ja fazia isso; fora do Vita cada shader novo era compilado na hora do desenho, com travadinha).
Uso: patch_gles.py <gs_gles.c> [shader_cache_block.inc]"""
import os, sys

RES_OLD = """    } else {   /* (build 258: Vita Settings > Resolution, 100 / 90 / 80 / 70% of the screen's, read here once) */
        float p = (float)ux_res_pct() / 100.0f;
        if (!(p >= 0.5f && p <= 1.0f)) p = 1.0f;
        s_rsx = 960.0f / 512.0f * p;
        s_rsy = 544.0f / 448.0f * p;
    }
"""
RES_NEW = """    } else {   /* (Android build: a % of the output picture from the launcher, IW_RES_PCT; else the game's own 100 / 90 / 80 / 70) */
        int sw = 960, sh = 544;
        plat_gl_screen(&sw, &sh);
        float p = (float)ux_res_pct() / 100.0f;
        const char *pe = getenv("IW_RES_PCT");
        float q = pe ? (float)atof(pe) / 100.0f : 0.0f;
        if (q >= 0.25f && q <= 4.0f)
            p = q;
        else if (!(p >= 0.5f && p <= 1.0f))
            p = 1.0f;
        s_rsx = (float)sw / 512.0f * p;
        s_rsy = (float)sh / 448.0f * p;
        if (s_rsx > 4.0f) s_rsx = 4.0f;   /* (the GS's 1024-wide memory times this must stay a texture the GPU takes) */
        if (s_rsy > 4.0f) s_rsy = 4.0f;
    }
"""
PROG_DECL = """static GLuint program_compile(const char *vs, const char *fs, int blit);
static GLuint program(const char *vs, const char *fs, int blit) {
"""
PROG_TAIL_OLD = """#else
    return program_compile(vs, fs, blit);
#endif
}
static GLuint program_compile("""
PROG_TAIL_NEW = """#elif defined(__ANDROID__) || defined(IW_SHADER_CACHE_TEST)
    return program_cached(vs, fs, blit);
#else
    return program_compile(vs, fs, blit);
#endif
}
static GLuint program_compile("""

SNAP_ANCHOR = "static GLuint s_snap_tex, s_snap_fbo;\n"
CS_OLD = """                int sw = x1 - x0, sh = y1 - y0;
                uint32_t *px = sw > 0 && sh > 0 ? malloc((size_t)sw * sh * 4) : NULL;
                if (px) {
                    for (int yy = 0; yy < sh; yy++) {
                        int sy = (int)((float)(yy + y0) / s_rsy) - (int)o->y;
                        sy = sy < 0 ? 0 : sy >= (int)o->h ? (int)o->h - 1 : sy;
                        for (int xx = 0; xx < sw; xx++) {
                            int sx = (int)((float)(xx + x0) / s_rsx) - (int)o->x;
                            sx = sx < 0 ? 0 : sx >= (int)o->w ? (int)o->w - 1 : sx;
                            px[yy * sw + xx] = o->pixels[sy * (int)o->w + sx];
                        }
                    }
                    glTexSubImage2D(GL_TEXTURE_2D, 0, x0, y0, sw, sh, GL_RGBA, GL_UNSIGNED_BYTE, px);
                    free(px);
                }
"""
CS_NEW = """                int sw = x1 - x0, sh = y1 - y0;
                const uint32_t *px = iw_copy_scaled(o->pixels, (int)o->w, (int)o->h, (int)o->x, (int)o->y, x0, y0, sw, sh, s_rsx, s_rsy);
                if (px)
                    glTexSubImage2D(GL_TEXTURE_2D, 0, x0, y0, sw, sh, GL_RGBA, GL_UNSIGNED_BYTE, px);
"""

def main():
    path = sys.argv[1]
    inc = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "shader_cache_block.inc")
    s = open(path, encoding='utf-8').read()
    done = []
    if "IW_RES_PCT" not in s:
        if s.count(RES_OLD) != 1:
            print("ERRO: trecho de res_init nao encontrado em", path); sys.exit(1)
        s = s.replace(RES_OLD, RES_NEW); done.append("resolucao")
    if "program_cached" not in s:
        if s.count(PROG_DECL) != 1 or s.count(PROG_TAIL_OLD) != 1:
            print("ERRO: trecho de program() nao encontrado em", path); sys.exit(1)
        block = open(inc, encoding='utf-8').read()
        s = s.replace(PROG_DECL, PROG_DECL.split("\n")[0] + "\n" + block + "\n" + PROG_DECL.split("\n")[1] + "\n")
        s = s.replace(PROG_TAIL_OLD, PROG_TAIL_NEW); done.append("cache de shaders")
    if "iw_copy_scaled" not in s:
        cs = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "copy_scaled.inc"), encoding='utf-8').read()
        if s.count(SNAP_ANCHOR) != 1 or s.count(CS_OLD) != 1:
            print("ERRO: trecho da copia escalada nao encontrado em", path); sys.exit(1)
        s = s.replace(CS_OLD, CS_NEW).replace(SNAP_ANCHOR, cs + "\n" + SNAP_ANCHOR)
        done.append("copia escalada")
    if done:
        open(path, 'w', encoding='utf-8').write(s)
        print("gs_gles.c ajustado:", ", ".join(done))
    else:
        print("gs_gles.c: ja ajustado")

main()
