/* vkgl.h - a camada GL-sobre-Vulkan: implementa, com os mesmos nomes de gl2.h trocados para vkgl_gl* (vkgl_rename.h), as chamadas OpenGL ES que o
 * gs_gles.c usa, em cima do vkcore. O jogo compila o MESMO gs_gles.c contra ela: toda a logica do GS (listas, alvos, estado) e a do jogo. */
#ifndef VKGL_H
#define VKGL_H

#include "vkcore.h"

/* Usa o contexto Vulkan ja criado (dispositivo e fila prontos). w x h: o tamanho do "framebuffer padrao". Sem tela (testes): ele e uma imagem
   fora da tela, lida com glReadPixels. Devolve 0, ou -1 (motivo em vkgl_last_error()). */
int vkgl_init_headless(VkcCtx *c, int w, int h);
void vkgl_shutdown(void);
const char *vkgl_last_error(void);
/* 1 se alguma chamada nao pode ser atendida (shader desconhecido, formato nao suportado...): o jogo deve voltar ao OpenGL */
int vkgl_failed(void);
/* quantos pipelines e quantas submissoes foram feitos (estatistica de teste) */
void vkgl_stats(unsigned *pipelines, unsigned *submits, unsigned *passes);

/* apresentacao numa superficie ja criada no VkcCtx (c->surface). present: */
enum { VKGL_PRESENT_OK = 0, VKGL_PRESENT_STALE = 1, VKGL_PRESENT_LOST = 2, VKGL_PRESENT_ERROR = -1 };
/* cache de pipelines em disco: o caminho (antes de iniciar) e a gravacao (so grava se houve pipeline novo) */
void vkgl_set_cache(const char *path);
void vkgl_save_cache(void);
int vkgl_swap_create(void);
void vkgl_swap_destroy(void);
int vkgl_swap_present(void);
/* (testes) o que iria para a tela, em BGRA, num tamanho dado; e o maior numero de alocacoes de memoria de imagem ao mesmo tempo */
int vkgl_debug_screen(void *out_bgra, int w, int h);
unsigned vkgl_alloc_peak(void);

/* as costuras de plataforma do gs_gles.c (nomes plat_gl_* renomeados) */
int vkgl_plat_gl_init(void);
void vkgl_plat_gl_present(int w, int h);
void vkgl_plat_gl_screen(int *w, int *h);
void *vkgl_plat_gl_proc(const char *name);

#endif
