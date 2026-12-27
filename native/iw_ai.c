/* iw_ai.c - nivel da CPU escolhido no launcher (ver tools/patch_ai.py). */
#include "rt.h"

int g_iw_cpu_level = -1;   /* -1: o do jogo; 0..15: forcado */

unsigned iw_cpu_level(unsigned entry, unsigned game) {
    static int logs;
    unsigned fighter = (entry - 0x54FF00u) / 0xB8u;
    int want = g_iw_cpu_level;
    unsigned use = want >= 0 && want <= 15 ? (unsigned)want : game;
    if (logs < 40) {
        logs++;
        rt_log("ai: lutador %u: nivel do jogo %d, usado %d", fighter, (int)(int8_t)game, (int)(int8_t)use);
    }
    return use;
}
