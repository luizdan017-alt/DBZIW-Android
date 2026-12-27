/* vktest_main.c - roda o autoteste no computador (driver de software + camadas de validacao). */
#include <stdio.h>
#include <string.h>
#include "vkselftest.h"

static void out(void *u, const char *line) {
    (void)u;
    puts(line);
}

int main(int argc, char **argv) {
    VkcSelftestOpts o;
    memset(&o, 0, sizeof o);
    o.libname = "libvulkan.so.1";
    o.validate = argc > 1 && !strcmp(argv[1], "novalid") ? 0 : 1;
    o.surface_kind = VKC_SURFACE_HEADLESS;
    return vkc_selftest(&o, out, NULL);
}
