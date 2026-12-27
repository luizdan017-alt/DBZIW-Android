/* vkhost.h - liga a vkgl a uma janela: cria o contexto Vulkan, acompanha a troca de Surface e implementa plat_gl_init/present
 * do backend Vulkan (compilar vkgl.c com -DVKGL_HOST). Quem usa (plat_android.c, ou o teste no computador) da as operacoes. */
#ifndef VKHOST_H
#define VKHOST_H

#include "vkgl.h"

typedef struct {
    /* a janela atual (com uma referencia que o chamador devolve em release) e o numero da troca. wait: espera haver uma. */
    void *(*window)(void *user, unsigned *gen, int wait);
    void (*release)(void *user, void *win);
    int (*surface)(VkcCtx *c, void *win);   /* cria c->surface; 0 = ok */
    void (*before_present)(void *user);     /* (pausa do jogo) */
    void (*presented)(void *user);          /* um quadro foi para a tela */
    void (*failed)(void *user, const char *why);
    void *user;
} VkHostOps;

/* Cria tudo (instancia, dispositivo, vkgl com framebuffer w x h, swapchain). 0 = o Vulkan pode ser usado. -1 = nao (motivo no log e
 * em why); a janela fica livre para o EGL. */
int vkhost_start(const VkHostOps *ops, const char *libname, int w, int h, int validate, VkcLog log, void *log_user, char *why, size_t why_cap);
VkcCtx *vkhost_ctx(void);

#endif
