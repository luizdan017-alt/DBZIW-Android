#!/usr/bin/env bash
# Compila o APK no Linux x86-64 (GitHub Actions) com o Android NDK.
# Arquivos pessoais (na raiz do repositorio ou em inputs/): SLUS_218.42 (obrigatorio), arte-privada.zip e debug.keystore.
# Ambiente: ANDROID_HOME e ANDROID_NDK_LATEST_HOME (ou ANDROID_NDK_HOME).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
W="${WORK:-${RUNNER_TEMP:-/tmp}/dbziw}"; rm -rf "$W"; mkdir -p "$W"
OUT="${OUT:-$ROOT/out}"; rm -rf "$OUT"; mkdir -p "$OUT"
die() { echo "::error::$*"; exit 1; }
step() { echo "::endgroup::"; echo "::group::$*"; }
find_input() { local f; for f in "$ROOT/$1" "$ROOT/inputs/$1"; do [ -f "$f" ] && { echo "$f"; return; }; done; true; }

VITA_REPO="https://github.com/arielxflores/DBZ-Infinite-World-Vita.git"
VITA_COMMIT="679fb72a66a7245ff3d9ede841605bd969c85ad1"   # tag v1.1
ELF_SHA1="809149383c0052f4968203d49dd1b65b5b887cd8"      # SLUS_218.42 (USA)
VERSION_CODE=14; VERSION_NAME=1.5
JOBS="${JOBS:-$(nproc)}"

echo "::group::Conferencia"
ELF="$(find_input SLUS_218.42)"
[ -n "$ELF" ] || die "Falta o SLUS_218.42: envie o arquivo para a raiz do repositorio (extraido da sua ISO USA)"
[ "$(sha1sum "$ELF" | cut -d' ' -f1)" = "$ELF_SHA1" ] || die "SLUS_218.42 nao e o da versao USA (SHA-1 diferente)"
NDK="${ANDROID_NDK_LATEST_HOME:-${ANDROID_NDK_HOME:?NDK nao encontrado}}"
TC="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
CC="$TC/aarch64-linux-android26-clang"; CXX="$CC++"
[ -x "$CC" ] || die "NDK sem $CC"
BT="$(ls -d "${ANDROID_HOME:?}"/build-tools/* | sort -V | tail -n 1)"
# so plataformas finais (nada de -beta nem -ext)
JAR="$(ls -d "$ANDROID_HOME"/platforms/android-* | grep -E '/android-[0-9]+(\.[0-9]+)?$' | sort -V | tail -n 1)/android.jar"
echo "NDK $NDK | build-tools $BT | $JAR"

step "Runtime do port (v1.1)"
SRC="$W/vita"
git clone -q "$VITA_REPO" "$SRC"
git -C "$SRC" checkout -q "$VITA_COMMIT"

step "Gerar o codigo do jogo (gen-usa)"
GEN="$W/gen-usa"; GENA="$W/gen-arm64"; RT="$W/runtime"; mkdir -p "$GEN" "$GENA"
ELF="$(cd "$(dirname "$ELF")" && pwd)/SLUS_218.42"
( cd "$SRC"
  python3 tools/iwrecomp/emit.py "$ELF" iw_funcs_usa.csv "$GEN" --hle config/hle.txt --entries config/entries_usa.txt --boot SLUS_218.42 --sp-names --cs-elide --merge-tails
  python3 tools/vu/vurecomp.py "$ELF" "$GEN/vu1_rec.c"
  python3 tools/vu/vuwords.py "$ELF" "$GEN/vu1_words.c"
  VUSPLIT=4 python3 tools/vu/vunative.py "$ELF" "$GEN/vu1_native.c" )
[ "$(ls "$GEN" | wc -l)" -eq 74 ] || die "gen-usa deveria ter 74 arquivos e tem $(ls "$GEN" | wc -l)"

step "Ajustes para arm64 e para o renderizador"
python3 "$ROOT/tools/patch_ai.py" "$GEN"
cp -r "$SRC/runtime" "$RT"
[ "$(sed -n 266p "$RT/iwcpu.h")" = "#if defined(IW_NEON)" ] || die "iwcpu.h linha 266 nao e a esperada"
sed -i '266s/#if defined(IW_NEON)/#if defined(IW_NEON) \&\& defined(__arm__)/' "$RT/iwcpu.h"
for f in vu1_native.c vu1_native_p1.c vu1_native_p2.c vu1_native_p3.c vu1_native_p4.c; do
  sed 's/defined(__ARM_NEON)/(defined(__ARM_NEON) \&\& defined(__arm__))/g' "$GEN/$f" > "$GENA/$f"
done
python3 "$ROOT/tools/patch_gles.py" "$RT/gpu/gs_gles.c" "$ROOT/tools/shader_cache_block.inc"

NAT="$ROOT/native"; OBJ="$W/obj"; mkdir -p "$OBJ"
CFLAGS="-std=gnu11 -fPIC -fvisibility=hidden -fno-strict-aliasing -w -I$RT -I$GEN -I$RT/gsref -I$RT/gpu -I$ROOT/native -DIW_GSREF -DIW_SP_RAW"

step "Renderizadores OpenGL ES e Vulkan (backend duplo)"
python3 "$ROOT/tools/extract_gs_glsl.py" "$RT/gpu/gs_gles.c" "$W/glsl" >/dev/null
python3 "$ROOT/tools/gen_glsl_ids.py" "$W/glsl" --check "$NAT/vk/gs_glsl_ids.h" || die "os shaders do gs_gles.c nao sao os que o Vulkan conhece"
D="$W/dual"; mkdir -p "$D/gen"
$CC $CFLAGS -O0 -c "$RT/gpu/gs_gles.c" -o "$D/probe_gs.o"
$CC $CFLAGS -O0 -c "$RT/gpu/movie_gl.c" -o "$D/probe_movie.o"
python3 "$ROOT/tools/dual_backend.py" gen "$D/gen" "$D/probe_gs.o" "$D/probe_movie.o"
for n in gs:gs_gles movie:movie_gl; do
  $CC $CFLAGS -O2 -fno-common -mno-global-merge -include "$D/gen/iw_glb.h" -c "$RT/gpu/${n#*:}.c" -o "$OBJ/glb_${n%:*}.o"
  $CC $CFLAGS -O2 -fno-common -mno-global-merge -include "$NAT/vk/vkgl_rename.h" -include "$D/gen/iw_vkb.h" -c "$RT/gpu/${n#*:}.c" -o "$OBJ/vkb_${n%:*}.o"
done
python3 "$ROOT/tools/dual_backend.py" weaken "$D/gen/iw_data.txt" "$OBJ/vkb_gs.o" "$OBJ/vkb_movie.o"
for n in vkgl vkhost; do $CC -std=gnu11 -fPIC -fvisibility=hidden -O2 -w -DVKGL_HOST -c "$NAT/vk/$n.c" -o "$OBJ/$n.o"; done
$CC -c "$D/gen/iw_dispatch.S" -o "$OBJ/dispatch.o"
$CC -std=gnu11 -fPIC -fvisibility=hidden -O2 -c "$D/gen/iw_dispatch.c" -o "$OBJ/dispatch_c.o"

step "Compilar o jogo ($JOBS por vez)"
LIST="$W/lista.txt"; : > "$LIST"
add() { printf '%s\n%s\n%s\n' "$1" "$OBJ/$(basename "$(dirname "$1")")_$(basename "${1%.c}").o" "$2" >> "$LIST"; }
for n in 1 2 3 4; do add "$GENA/vu1_native_p$n.c" -O2; done
add "$GEN/vu1_rec.c" -O2; add "$GENA/vu1_native.c" -O2
add "$GEN/vu1_words.c" -O1; add "$GEN/table.c" -O1
HOT="$(grep -l -E '^void F_(0028c5f0|00291748|0028d2b8)\(' "$GEN"/code_*.c)"
[ -n "$HOT" ] || die "nao achei o arquivo gerado do decodificador MPEG"
for f in "$GEN"/code_*.c; do case " $(echo $HOT) " in *" $f "*) add "$f" -O3 ;; *) add "$f" -O1 ;; esac; done
echo "decodificador MPEG com -O3: $(echo $HOT | xargs -n1 basename | tr '\n' ' ')"
for n in main kernel hw gs vif mmi vu0 iop cdimage pad mc cri ams audio padscript movie hle_libc hle_skin hle_mesh wide upload_replace trace tasks plyworker qte tex_patch ux bars cheats hle_skel selftest calltrace; do add "$RT/$n.c" -O1; done
# Video de abertura: a unidade IPU emulada e o decodificador MPEG do jogo saturavam a thread principal e o som falhava.
# Com -O1 o clang nao vetoriza os lacos (IDCT, conversao de cor), escritos para virar NEON.
add "$RT/ipu.c" -O3
for n in gsref/gs_core gsref/gs_vu1 gsref/gsref_shim; do add "$RT/$n.c" -O2; done
add "$NAT/iw_ai.c" -O2; add "$NAT/vk/vkcore.c" -O2; add "$NAT/vk/vkselftest.c" -O2
export CC CFLAGS
xargs -P "$JOBS" -n 3 sh -c '$CC $CFLAGS $2 -c "$0" -o "$1" || exit 255' < "$LIST" || die "um arquivo nao compilou (veja o erro acima)"
$CC $CFLAGS -O1 -DIW_VK -c "$NAT/plat_android.c" -o "$OBJ/plat_android.o"

step "Ligar libiw.so"
LIB="$W/stage/lib/arm64-v8a"; mkdir -p "$LIB"
WRAPS=""; for a in 002383a0 00203470 0011def8 0011dd40 0027b450 0013b760 001281a0; do WRAPS="$WRAPS -Wl,--wrap=F_$a"; done
$CC -shared -fPIC -o "$LIB/libiw.so" "$OBJ"/*.o $WRAPS -Wl,-z,noexecstack -Wl,--build-id=none -s -llog -landroid -lEGL -lGLESv2 -lm -ldl

step "Drivers Vulkan personalizados (libadrenotools)"
VKD="$NAT/vkdrv"
CXXF="-std=c++17 -fPIC -fvisibility=hidden -fno-exceptions -fno-rtti -O2 -w -I$VKD/include -I$VKD/lib/linkernsbypass -I$VKD/src -I$VKD/src/hook"
LNKF="-static-libstdc++ -Wl,-z,noexecstack -Wl,--build-id=none -s -llog -ldl"
LNS="$VKD/lib/linkernsbypass/android_linker_ns.cpp $VKD/lib/linkernsbypass/elf_soname_patcher.cpp"
DRV="$W/drv"; mkdir -p "$DRV"
drivers() {
  $CXX $CXXF -shared -Wl,-soname,libhook_impl.so -o "$DRV/libhook_impl.so" "$VKD/src/hook/hook_impl.cpp" $LNS $LNKF || return 1
  for h in main_hook file_redirect_hook gsl_alloc_hook; do
    $CC -std=gnu11 -fPIC -O2 -w -I"$VKD/src/hook" -shared -Wl,-soname,lib$h.so -Wl,-z,global -o "$DRV/lib$h.so" "$VKD/src/hook/$h.c" -L"$DRV" -lhook_impl -llog -ldl -s || return 1
  done
  $CXX $CXXF -shared -Wl,-soname,libvkdrv.so -o "$DRV/libvkdrv.so" "$VKD/src/iw_vkdrv.cpp" "$VKD/src/driver.cpp" $LNS -landroid $LNKF || return 1
  # sem pipe: com pipefail, "nm | grep -q" falha mesmo quando o simbolo existe (o grep fecha o pipe antes)
  local syms; syms="$("$TC/llvm-nm" -D "$DRV/libvkdrv.so")" || return 1
  case "$syms" in *" T iw_vkdrv_open"*) ;; *) echo "libvkdrv.so nao exporta iw_vkdrv_open"; return 1 ;; esac
}
# "if drivers" desliga o set -e dentro da funcao: por isso cada comando tem o seu "|| return 1"
if drivers; then cp "$DRV"/*.so "$LIB"/; else echo "::warning::APK sem suporte a driver personalizado (a libadrenotools nao compilou)"; fi

step "Java, recursos e APK"
cp -r "$ROOT/res" "$W/res"
ART="$(find_input arte-privada.zip)"
if [ -n "$ART" ]; then unzip -o -q -j "$ART" '*.webp' -d "$W/res/drawable-nodpi"; else echo "::warning::sem arte-privada.zip: o launcher usa as imagens substitutas"; fi
mkdir -p "$W/classes" "$W/dex"
javac -encoding UTF-8 -source 8 -target 8 -Xlint:-options -classpath "$JAR" -d "$W/classes" "$ROOT"/java/com/dbziw/game/*.java
find "$W/classes" -name '*.class' -print0 | xargs -0 "$BT/d8" --lib "$JAR" --min-api 26 --output "$W/dex"
"$BT/aapt2" compile --dir "$W/res" -o "$W/res.zip"
"$BT/aapt2" link -o "$W/unaligned.apk" --manifest "$ROOT/AndroidManifest.xml" -I "$JAR" --min-sdk-version 26 --target-sdk-version 30 \
  --version-code $VERSION_CODE --version-name $VERSION_NAME "$W/res.zip"
cp "$W/dex/classes.dex" "$W/stage/"
( cd "$W/stage" && zip -q -r "$W/unaligned.apk" classes.dex lib )
"$BT/zipalign" -f -p 4 "$W/unaligned.apk" "$W/aligned.apk"

step "Assinar"
KS="$(find_input debug.keystore)"
if [ -z "$KS" ]; then
  mkdir -p "$ROOT/inputs"; KS="$ROOT/inputs/debug.keystore"
  keytool -genkeypair -keystore "$KS" -storepass android -keypass android -alias dbziw -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=DBZIW Debug"
  echo "::warning::chave de assinatura NOVA criada em inputs/debug.keystore: desinstale o APK antigo antes de instalar (os saves dele sao apagados)"
fi
APK="$OUT/DBZIW_$VERSION_NAME.apk"
"$BT/apksigner" sign --ks "$KS" --ks-pass pass:android --key-pass pass:android --out "$APK" "$W/aligned.apk"
"$BT/apksigner" verify "$APK"
rm -f "$APK.idsig"
echo "::endgroup::"
echo "APK pronto: $APK ($(( $(stat -c %s "$APK") / 1048576 )) MB)"
