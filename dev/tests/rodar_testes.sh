#!/usr/bin/env bash
# Roda no computador/sandbox (Linux x86-64) todos os testes isolados desta pasta. Precisa: clang, openjdk-17-jdk-headless,
# libandroid-23-java, libandroid-json-java, mesa-vulkan-drivers, libvulkan-dev. Uso: (na pasta do projeto) bash dev/tests/rodar_testes.sh
set -u
cd "$(dirname "$0")/../.."; bad=0
AJ=/usr/share/java/com.android.android-23.jar; J=/usr/share/java/com.android.json.jar
step() { echo "== $1"; shift; "$@" || { echo "   >>> FALHOU"; bad=$((bad+1)); }; }
mkdir -p /tmp/iwt/stubs/android
printf '#pragma once\nstatic inline int android_get_device_api_level(void){extern int g_api;return g_api;}\n' > /tmp/iwt/stubs/android/api-level.h
printf '#pragma once\n#define ANDROID_LOG_WARN 5\nstatic inline int __android_log_print(int p,const char*t,const char*f,...){(void)p;(void)t;(void)f;return 0;}\n' > /tmp/iwt/stubs/android/log.h
step "copia escalada (equivalencia com o laco original)" bash -c 'clang -std=gnu11 -O2 -Wall -Wextra dev/tests/copy_scaled_test.c -o /tmp/iwt/cs && /tmp/iwt/cs'
step "opener do vkcore (lavapipe, validacao ligada)" bash -c 'cd native/vk && clang -std=gnu11 -g -I. ../../dev/tests/opener_test.c vkcore.c vkselftest.c -ldl -lm -o /tmp/iwt/op && /tmp/iwt/op | tail -5'
step "wrapper libvkdrv (pre-validacao)" bash -c 'clang++ -std=c++17 -Wall -Wextra -fno-exceptions -fno-rtti -I/tmp/iwt/stubs -Inative/vkdrv/include dev/tests/vkdrv_test.cpp native/vkdrv/src/iw_vkdrv.cpp -o /tmp/iwt/vd && /tmp/iwt/vd'
step "logica dos drivers em Java (importar, catalogo, download)" bash -c "rm -rf /tmp/iwt/cls /tmp/iwt/t && mkdir -p /tmp/iwt/cls /tmp/iwt/t && javac -encoding UTF-8 -source 8 -target 8 -Xlint:-options -cp $AJ -d /tmp/iwt/cls java/com/dbziw/game/*.java 2>&1 | grep -v '^Note'; javac -encoding UTF-8 -Xlint:-options -cp /tmp/iwt/cls:$J -d /tmp/iwt/t dev/tests/DriverLogicTest.java && java -cp /tmp/iwt/t:/tmp/iwt/cls:$J com.dbziw.game.DriverLogicTest | tail -3"
step "controles na tela: modelo PadLayout (padroes, JSON, toque, edicao, migracao)" bash -c "javac -encoding UTF-8 -Xlint:-options -cp /tmp/iwt/cls:$J -d /tmp/iwt/t dev/tests/PadLayoutTest.java && java -cp /tmp/iwt/t:/tmp/iwt/cls:$J com.dbziw.game.PadLayoutTest | grep -E 'FALHA|RESULTADO'"
if [ -n "${IW_GS_GLES:-}" ] && [ -f "$IW_GS_GLES" ] && command -v glslangValidator >/dev/null; then
  step "vkgl (GL sobre Vulkan): as MESMAS cenas de chamadas GL no GL de software e na vkgl (lavapipe, validacao ligada), 5 cenas x 12 x 3 sementes" bash -c "set -e; python3 tools/extract_gs_glsl.py '$IW_GS_GLES' /tmp/iwt/glsl >/dev/null; python3 tools/gen_slots.py >/dev/null; python3 tools/gen_spv.py >/dev/null; python3 tools/gen_glsl_ids.py /tmp/iwt/glsl >/dev/null; F='-std=gnu11 -O1 -g -Wno-missing-field-initializers -Inative/vk'; clang \$F -c dev/tests/gl_diff_gl.c -o /tmp/iwt/a.o; clang \$F -c dev/tests/gl_diff_vk.c -o /tmp/iwt/b.o; clang \$F -c dev/tests/gl_diff.c -o /tmp/iwt/c.o; clang \$F -c native/vk/vkgl.c -o /tmp/iwt/d.o; clang \$F -c native/vk/vkcore.c -o /tmp/iwt/e.o; clang /tmp/iwt/a.o /tmp/iwt/b.o /tmp/iwt/c.o /tmp/iwt/d.o /tmp/iwt/e.o -lEGL -lGLESv2 -ldl -lm -o /tmp/iwt/gldiff; for sd in 1 2 3; do /tmp/iwt/gldiff /tmp/iwt/glsl \$sd 12 | tail -1; done"
else
  echo "== vkgl (GL sobre Vulkan): PULADO (defina IW_GS_GLES=<caminho do gs_gles.c> e tenha glslangValidator, mesa EGL/GLES e lavapipe)"
fi
step "vkgl: memoria (5000 texturas, envios grandes)" bash -c 'clang -std=gnu11 -O1 -Inative/vk dev/tests/vkgl_mem_test.c native/vk/vkgl.c native/vk/vkcore.c -ldl -lm -o /tmp/iwt/mem && timeout 280 /tmp/iwt/mem | grep texturas; exit ${PIPESTATUS[0]}'
if [ -n "${IW_RT:-}" ] && [ -n "${IW_GS_GLES:-}" ]; then
  step "renderizador REAL do jogo nos dois backends (mesma biblioteca, despachante)" bash dev/tests/gs_real/rodar.sh "$IW_RT" "$IW_GS_GLES"
else
  echo "== renderizador real: PULADO (defina IW_RT=<pasta runtime do projeto Vita> e IW_GS_GLES)"
fi
echo; [ $bad -eq 0 ] && echo "TODOS OS TESTES PASSARAM" || echo "$bad GRUPO(S) FALHARAM"; exit $bad
