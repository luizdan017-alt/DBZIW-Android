/* Testa a pre-validacao de iw_vkdrv_open (src/iw_vkdrv.cpp) no computador: a chamada final da libadrenotools e trocada por um
 * stub (ela so roda no Android). Cobre: parametros vazios, Android antigo, ganchos ausentes, arquivo ausente, nao-ELF,
 * ELF de outra arquitetura, ELF arm64 valido (chega ao stub), barra final opcional nas pastas. */
#include <elf.h>
#include <initializer_list>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
int g_api = 30;
static char s_seen_hooks[512], s_seen_dir[512], s_seen_lib[128];
extern "C" {
void *adrenotools_open_libvulkan(int, int flags, const char *, const char *hooks, const char *dir, const char *lib, const char *, void **) {
    snprintf(s_seen_hooks, sizeof s_seen_hooks, "%s", hooks); snprintf(s_seen_dir, sizeof s_seen_dir, "%s", dir); snprintf(s_seen_lib, sizeof s_seen_lib, "%s", lib);
    return flags == 1 ? (void *)0x1234 : nullptr;
}
int iw_vkdrv_abi(void);
const char *iw_vkdrv_error(void);
void *iw_vkdrv_open(const char *, const char *, const char *);
}
static int bad;
static void check(const char *name, bool ok, const char *extra = "") { printf("[%s] %s %s\n", ok ? "OK" : "FALHA", name, extra); if (!ok) bad++; }
static void put(const char *path, const void *data, size_t n) { FILE *f = fopen(path, "wb"); fwrite(data, 1, n, f); fclose(f); }
int main() {
    char root[] = "/tmp/vkdrvtestXXXXXX"; mkdtemp(root);
    char hooks[300], drv[300]; snprintf(hooks, sizeof hooks, "%s/lib", root); snprintf(drv, sizeof drv, "%s/drv", root);
    mkdir(hooks, 0755); mkdir(drv, 0755);
    check("abi = 1", iw_vkdrv_abi() == 1);
    check("parametros vazios -> NULL", iw_vkdrv_open("", drv, "a.so") == nullptr && strstr(iw_vkdrv_error(), "vazios"));
    g_api = 28; check("Android 9 -> NULL com motivo", iw_vkdrv_open(hooks, drv, "a.so") == nullptr && strstr(iw_vkdrv_error(), "Android 10")); g_api = 29; check("Android 10 passa da checagem de versao", iw_vkdrv_open(hooks, drv, "a.so") == nullptr && !strstr(iw_vkdrv_error(), "Android 10")); g_api = 30;
    check("sem ganchos -> NULL e diz qual falta", iw_vkdrv_open(hooks, drv, "a.so") == nullptr && strstr(iw_vkdrv_error(), "libhook_impl.so"));
    for (const char *h : {"libhook_impl.so", "libmain_hook.so", "libfile_redirect_hook.so", "libgsl_alloc_hook.so"}) { char p[400]; snprintf(p, sizeof p, "%s/%s", hooks, h); put(p, "x", 1); }
    check("driver ausente -> NULL", iw_vkdrv_open(hooks, drv, "a.so") == nullptr && strstr(iw_vkdrv_error(), "nao abriu"));
    char p[400]; snprintf(p, sizeof p, "%s/a.so", drv);
    put(p, "isto nao e ELF, so texto, mais de sessenta e quatro bytes para a leitura do cabecalho inteiro......", 100);
    check("arquivo que nao e ELF -> NULL", iw_vkdrv_open(hooks, drv, "a.so") == nullptr && strstr(iw_vkdrv_error(), "arm64"));
    Elf64_Ehdr eh; memset(&eh, 0, sizeof eh); memcpy(eh.e_ident, ELFMAG, SELFMAG); eh.e_ident[EI_CLASS] = ELFCLASS64; eh.e_type = ET_DYN; eh.e_machine = EM_X86_64;
    put(p, &eh, sizeof eh);
    check("ELF x86-64 -> NULL", iw_vkdrv_open(hooks, drv, "a.so") == nullptr && strstr(iw_vkdrv_error(), "arm64"));
    eh.e_machine = EM_AARCH64; eh.e_type = ET_EXEC; put(p, &eh, sizeof eh);
    check("ELF arm64 executavel (nao .so) -> NULL", iw_vkdrv_open(hooks, drv, "a.so") == nullptr);
    eh.e_type = ET_DYN; put(p, &eh, sizeof eh);
    void *h = iw_vkdrv_open(hooks, drv, "a.so");
    check("ELF arm64 valido chega a libadrenotools", h == (void *)0x1234 && iw_vkdrv_error()[0] == 0);
    char want_hooks[400], want_drv[400]; snprintf(want_hooks, sizeof want_hooks, "%s/", hooks); snprintf(want_drv, sizeof want_drv, "%s/", drv);
    check("as pastas chegam com barra final (a libadrenotools concatena)", !strcmp(s_seen_hooks, want_hooks) && !strcmp(s_seen_dir, want_drv) && !strcmp(s_seen_lib, "a.so"));
    char drv2[400], hooks2[400]; snprintf(drv2, sizeof drv2, "%s/", drv); snprintf(hooks2, sizeof hooks2, "%s/", hooks);
    h = iw_vkdrv_open(hooks2, drv2, "a.so");
    check("pastas ja com barra nao duplicam", h && !strcmp(s_seen_dir, want_drv) && !strcmp(s_seen_hooks, want_hooks));
    char cmd[400]; snprintf(cmd, sizeof cmd, "rm -rf %s", root); if (system(cmd)) {}
    printf(bad ? "RESULTADO: %d FALHA(S)\n" : "RESULTADO: TUDO CERTO\n", bad);
    return bad != 0;
}
