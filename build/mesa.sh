#!/bin/zsh
# Build the Windows OpenGL driver used by the game: Mesa 26.3.1 WGL + Zink (OpenGL on Vulkan),
# cross-compiled with Homebrew LLVM clang and mingw-w64.
# Patches (patches/mesa), all applied; the ones marked opt-in do nothing unless enabled at run time:
#   0001 glthread for WGL (opt-in)              0002 Zink fence fast path (on)
#   0003 STALZONE_MESA_STATS counters (opt-in)  0004-0006 frame/GL timing CSV (opt-in)
#   0007 Zink async pipelines (on with ZINK_ASYNC_PIPELINES=1, which `stalzone play` sets)
# Output: $OUT/mesa/{opengl32.dll,libgallium_wgl.dll,libwinpthread-1.dll}
set -euo pipefail
source "${0:A:h}/common.sh"
MESA_URL="https://archive.mesa3d.org/mesa-26.3.1.tar.xz"
MESA_SHA256="4e4e438eac7b840a9383988cbb7c08dad8041da544b9319fc26d319fa7348961"
SRC="$BUILD/mesa-26.3.1"
OBJ="$BUILD/build-mesa"
VENV="$BUILD/venv-mesa"
fetch "$MESA_URL" "$DOWNLOADS/${MESA_URL:t}" "$MESA_SHA256"

if [[ ! -d "$VENV" ]]; then
  python3 -m venv "$VENV"
  "$VENV/bin/pip" install --quiet mako packaging pyyaml
fi
export PATH="$BREW/opt/bison/bin:$BREW/opt/flex/bin:$VENV/bin:$BREW/bin:$PATH"

rm -rf "$SRC" "$OBJ"
tar -xJf "$DOWNLOADS/${MESA_URL:t}" -C "$BUILD"
for p in "$PATCHES"/mesa/000[1-7]-*.patch; do (cd "$SRC" && patch -p1 --forward < "$p"); done
cp "$PATCHES/mesa/stz_trace.h" "$SRC/src/gallium/auxiliary/util/"
cp "$PATCHES/mesa/stz_present.inc" "$SRC/src/gallium/frontends/wgl/"
cross="$BUILD/mingw64-clang-cross.ini"
sed "s|/opt/homebrew|$BREW|g" "$PATCHES/mesa/mingw64-clang-cross.ini" > "$cross"

meson setup "$OBJ" "$SRC" --cross-file "$cross" --buildtype=release \
  -Db_ndebug=true -Dplatforms=windows -Dgallium-drivers=zink -Dvulkan-drivers= -Dllvm=disabled \
  -Dzlib=disabled -Dzstd=disabled -Dexpat=disabled -Dshared-glapi=enabled -Dgles1=disabled \
  -Dgles2=disabled -Dmicrosoft-clc=disabled -Dspirv-to-dxil=false -Dmin-windows-version=7
ninja -C "$OBJ" src/gallium/targets/wgl/libgallium_wgl.dll src/gallium/targets/libgl-gdi/opengl32.dll

mkdir -p "$OUT/mesa"
cp "$OBJ/src/gallium/targets/wgl/libgallium_wgl.dll" "$OBJ/src/gallium/targets/libgl-gdi/opengl32.dll" "$OUT/mesa/"
cp "$BREW/opt/mingw-w64/toolchain-x86_64/x86_64-w64-mingw32/bin/libwinpthread-1.dll" "$OUT/mesa/"
print "==> $OUT/mesa"
