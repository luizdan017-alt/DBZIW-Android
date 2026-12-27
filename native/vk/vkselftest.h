/* vkselftest.h - autoteste do Vulkan (etapa 1 do renderizador Vulkan nativo). */
#ifndef VKSELFTEST_H
#define VKSELFTEST_H

#include "vkcore.h"

enum { VKC_SURFACE_NONE = 0, VKC_SURFACE_ANDROID = 1, VKC_SURFACE_HEADLESS = 2 };

typedef struct {
    const char *libname;   /* NULL = "libvulkan.so" */
    int validate;          /* ligar as camadas de validacao, se existirem */
    int surface_kind;      /* VKC_SURFACE_* */
    void *window;          /* ANativeWindow* (VKC_SURFACE_ANDROID) */
} VkcSelftestOpts;

/* Roda tudo; cada linha de resultado vai para log. Retorna o numero de testes que FALHARAM (0 = tudo certo). */
int vkc_selftest(const VkcSelftestOpts *o, VkcLog log, void *user);

#endif
