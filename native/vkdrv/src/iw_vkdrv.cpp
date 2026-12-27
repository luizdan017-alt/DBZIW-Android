/* libvkdrv.so: abre a libvulkan do aparelho com um driver Vulkan personalizado (Turnip, PanVK, Qualcomm mais novo),
 * por meio da libadrenotools (BSD-2, Billy Laws; fontes em src/ e lib/linkernsbypass/, copiados do projeto
 * dfdx047/Tenkaichi3DecompAndroid, port/third_party/libadrenotools).
 *
 * Esta biblioteca e SEPARADA do libiw.so de proposito: se ela nao compilar ou nao carregar, o jogo continua
 * funcionando com o driver do sistema. O libiw.so a abre por dlopen("libvkdrv.so"). */
#include <adrenotools/driver.h>
#include <android/api-level.h>
#include <android/log.h>
#include <dlfcn.h>
#include <elf.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define TAG "iw-vkdrv"
#define EXPORT extern "C" __attribute__((visibility("default")))

static char s_err[512];

static void fail(const char *fmt, const char *a, const char *b) {
    snprintf(s_err, sizeof s_err, fmt, a ? a : "", b ? b : "");
    __android_log_print(ANDROID_LOG_WARN, TAG, "%s", s_err);
}

/* 1 = esta versao do wrapper (o libiw.so confere) */
EXPORT int iw_vkdrv_abi(void) { return 1; }

/* o motivo da ultima falha de iw_vkdrv_open ("" = nenhuma) */
EXPORT const char *iw_vkdrv_error(void) { return s_err; }

/* hooks: pasta das bibliotecas nativas do app (applicationInfo.nativeLibraryDir)
 * driverDir: pasta privada do driver (files/drivers/<id>)   driverLib: nome do .so dentro dela
 * Devolve o handle da libvulkan aberta pelo driver (dlsym "vkGetInstanceProcAddr"), ou NULL. */
EXPORT void *iw_vkdrv_open(const char *hooks, const char *driverDir, const char *driverLib) {
    s_err[0] = 0;
    if (!hooks || !hooks[0] || !driverDir || !driverDir[0] || !driverLib || !driverLib[0]) {
        fail("parametros vazios%s%s", "", "");
        return nullptr;
    }
    if (android_get_device_api_level() < 29) {
        fail("precisa do Android 10 ou mais novo (a libadrenotools usa memfd)%s%s", "", "");
        return nullptr;
    }
    /* as quatro bibliotecas de gancho precisam estar na pasta nativa do app (o APK foi montado com elas) */
    static const char *const k_hooks[] = {"libhook_impl.so", "libmain_hook.so", "libfile_redirect_hook.so", "libgsl_alloc_hook.so"};
    char path[1400];
    struct stat st;
    for (const char *h : k_hooks) {
        snprintf(path, sizeof path, "%s/%s", hooks, h);
        if (stat(path, &st) != 0) {
            fail("falta %s na pasta nativa do app (%s)", h, hooks);
            return nullptr;
        }
    }
    /* o driver: arquivo presente, ELF de 64 bits, arm64, biblioteca compartilhada */
    char dir[1100];
    snprintf(dir, sizeof dir, "%s%s", driverDir, driverDir[strlen(driverDir) - 1] == '/' ? "" : "/");
    char hk[1100];
    snprintf(hk, sizeof hk, "%s%s", hooks, hooks[strlen(hooks) - 1] == '/' ? "" : "/");
    snprintf(path, sizeof path, "%s%s", dir, driverLib);
    FILE *f = fopen(path, "rb");
    if (!f) {
        fail("nao abriu o driver %s%s", path, "");
        return nullptr;
    }
    Elf64_Ehdr eh;
    size_t n = fread(&eh, 1, sizeof eh, f);
    fclose(f);
    if (n != sizeof eh || memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0 || eh.e_ident[EI_CLASS] != ELFCLASS64 ||
        eh.e_machine != EM_AARCH64 || eh.e_type != ET_DYN) {
        fail("%s nao e uma biblioteca arm64 de 64 bits%s", driverLib, "");
        return nullptr;
    }
    void *h = adrenotools_open_libvulkan(RTLD_NOW, ADRENOTOOLS_DRIVER_CUSTOM, nullptr, hk, dir, driverLib, nullptr, nullptr);
    if (!h) {
        fail("a libadrenotools nao conseguiu abrir %s (veja o logcat, etiqueta adrenotools)%s", driverLib, "");
        return nullptr;
    }
    return h;
}
