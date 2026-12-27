/* Teste do opener do vkcore (driver personalizado): 1) opener entrega a libvulkan -> custom_driver=1;
 * 2) opener falha (NULL) -> aviso e cai na libvulkan do sistema; 3) sem opener -> sistema. Roda o autoteste inteiro em cada caso. */
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include "vkcore.h"
#include "vkselftest.h"

static int s_calls, s_warn, s_custom_line;
static void logf_(void *u, const char *line) {
    (void)u;
    if (strstr(line, "AVISO: o driver personalizado nao abriu")) s_warn++;
    if (strstr(line, "DRIVER PERSONALIZADO")) s_custom_line++;
    if (strstr(line, "[FALHA]") || strstr(line, "RESULTADO") || strstr(line, "passaram")) printf("   %s\n", line);
}
static void *open_ok(void *u, const char *name) { (void)u; s_calls++; (void)name; void *h = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL); return h; }
static void *open_fail(void *u, const char *name) { (void)u; (void)name; s_calls++; return NULL; }

static int run(const char *tag, VkcOpener op, int want_calls, int want_warn, int want_custom) {
    s_calls = s_warn = s_custom_line = 0;
    vkc_set_opener(op, NULL);
    VkcSelftestOpts o; memset(&o, 0, sizeof o);
    o.libname = "libvulkan.so"; o.validate = 1; o.surface_kind = VKC_SURFACE_NONE;
    int fails = vkc_selftest(&o, logf_, NULL);
    int ok = fails == 0 && s_calls == want_calls && s_warn == want_warn && s_custom_line == want_custom;
    printf("[%s] %s: falhas=%d opener chamado %dx (esperado %d), avisos %d (esperado %d), linha 'DRIVER PERSONALIZADO' %d (esperado %d)\n",
           ok ? "OK" : "FALHA", tag, fails, s_calls, want_calls, s_warn, want_warn, s_custom_line, want_custom);
    return ok ? 0 : 1;
}
int main(void) {
    int bad = 0;
    bad += run("sem opener", NULL, 0, 0, 0);
    bad += run("opener entrega a libvulkan", open_ok, 1, 0, 1);
    bad += run("opener falha (cai no sistema)", open_fail, 1, 1, 0);
    printf(bad ? "RESULTADO: %d CASO(S) FALHARAM\n" : "RESULTADO: TODOS OS CASOS PASSARAM\n", bad);
    return bad != 0;
}
