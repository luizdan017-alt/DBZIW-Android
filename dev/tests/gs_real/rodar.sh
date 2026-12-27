#!/usr/bin/env bash
# uso: bash dev/tests/gs_real/rodar.sh <runtime do projeto Vita> <gs_gles.c ja ajustado pelo patch_gles.py>
set -eu
P="$(cd "$(dirname "$0")/../../.." && pwd)"; R="$1"; GS="$2"; O=/tmp/iwt/gsreal; rm -rf $O; mkdir -p $O/gen
F="-std=gnu11 -w -O1 -g -fPIC -fvisibility=hidden -I$R -I$R/gsref -I$R/gpu -DIW_GSREF -DIW_SP_RAW"
cp "$GS" $R/gpu/.gs_gles_teste.c; trap 'rm -f $R/gpu/.gs_gles_teste.c' EXIT
SRC=("$R/gpu/.gs_gles_teste.c" "$R/gpu/movie_gl.c")
i=0; for s in "${SRC[@]}"; do clang $F -c "$s" -o $O/probe$i.o; i=$((i+1)); done
python3 $P/tools/dual_backend.py gen $O/gen $O/probe0.o $O/probe1.o
i=0; for s in "${SRC[@]}"; do
  clang $F -fno-common -include $O/gen/iw_glb.h -c "$s" -o $O/glb$i.o
  clang $F -fno-common -include $P/native/vk/vkgl_rename.h -include $O/gen/iw_vkb.h -c "$s" -o $O/vkb$i.o
  i=$((i+1)); done
python3 $P/tools/dual_backend.py weaken $O/gen/iw_data.txt $O/vkb0.o $O/vkb1.o
for n in gs_core gs_vu1 gsref_shim; do clang $F -c $R/gsref/$n.c -o $O/$n.o; done
V="-std=gnu11 -O1 -g -Wall -Wno-missing-field-initializers -I$P/native/vk"
for n in vkgl vkcore vkhost; do clang $V -DVKGL_HOST -c $P/native/vk/$n.c -o $O/$n.o; done
clang $V -c $P/dev/tests/gs_real/harness.c -o $O/harness.o
clang -c $O/gen/iw_dispatch.S -o $O/dispatch.o
clang -std=gnu11 -O1 -c $O/gen/iw_dispatch.c -o $O/dispatch_c.o
python3 $P/dev/tests/gs_real/gen_stubs.py $O/stubs.c $O/*[!e]*.o >/dev/null
clang -w -fno-builtin -c $O/stubs.c -o $O/stubs.o
rm $O/probe*.o
clang $O/*.o -o $O/harness -lEGL -lGLESv2 -ldl -lm -lpthread
export EGL_PLATFORM=surfaceless
cd $O
timeout 120 ./harness gl $O/gl.raw 60 > gl.log 2>&1 || { tail -5 gl.log; exit 1; }
timeout 250 ./harness vk $O/vk.raw 60 7 > vk.log 2>&1 || { grep -v '\[rt\]' vk.log | tail -15; exit 1; }
grep '^vk:' vk.log
python3 $P/dev/tests/gs_real/comparar.py gl.raw vk.raw
# Vulkan indisponivel: tem de recusar sem cair (o jogo segue no OpenGL)
rc=0; VK_ICD_FILENAMES=/nao/existe VK_DRIVER_FILES=/nao/existe timeout 60 ./harness vk $O/x.raw 1 > nv.log 2>&1 || rc=$?
grep '^vkhost_start' nv.log && [ $rc -eq 1 ] && echo "sem driver Vulkan: recusado sem travar"
