#!/bin/zsh
# Rebuild the two Wine files we patch (winemac.so, kernelbase.dll) from CodeWeavers'
# open-source CrossOver 24.0.7 code, matching the Sikarugir CX 24.0.7 engine.
#   patches/wine/0003: show layered windows (without it the EXBO launcher window never appears)
#   patches/wine/0004: api-set fallback (fixes "entry point free ... api-ms-win-crt-heap" in jvm.dll)
# Output: $OUT/wine/x86_64-unix/winemac.so, $OUT/wine/x86_64-windows/kernelbase.dll
set -euo pipefail
source "${0:A:h}/common.sh"
CX_URL="https://media.codeweavers.com/pub/crossover/source/crossover-sources-24.0.7.tar.gz"
CX_SHA256="56749e926df9f0437dbcea259cf0bff6657a43871af50182887fe15a84fc2e4e"
SRC="$BUILD/cx24-wine"
OBJ="$BUILD/build-cx24"
fetch "$CX_URL" "$DOWNLOADS/${CX_URL:t}" "$CX_SHA256"

if [[ ! -d "$SRC" ]]; then
  tmp=$(mktemp -d "$BUILD/.cx.XXXXXX")
  tar -xzf "$DOWNLOADS/${CX_URL:t}" -C "$tmp" sources/wine
  mv "$tmp/sources/wine" "$SRC"; rm -rf "$tmp"
  for p in "$PATCHES"/wine/*.patch; do (cd "$SRC" && patch -p1 --forward < "$p"); done
fi
# CodeWeavers' build system normally generates this header; only winedbg's crash dialog uses it.
for h in "$SRC/include/distversion.h" "$SRC/programs/winedbg/distversion.h"; do
  cat > "$h" <<'EOF'
#define WINDEBUG_WHAT_HAPPENED_MESSAGE "This program has encountered a serious problem and needs to close."
#define WINDEBUG_USER_SUGGESTION_MESSAGE "If this problem persists, please report it."
EOF
done

mkdir -p "$OBJ"
if [[ ! -f "$OBJ/Makefile" ]]; then
  export PATH="$BREW/opt/bison/bin:$BREW/opt/flex/bin:$BREW/bin:$PATH"
  # Same deployment target as the Sikarugir engine. MoltenVK soname: in Sikarugir that file is the Vulkan loader.
  # --build/--host: on an arm64 Mac configure would otherwise detect an ARM64 host and set up a WoW64 build.
  (cd "$OBJ" && "$SRC/configure" --build=x86_64-apple-darwin --host=x86_64-apple-darwin \
    CC="clang -arch x86_64 -mmacosx-version-min=10.15" OBJC="clang -arch x86_64 -mmacosx-version-min=10.15" \
    ac_cv_lib_soname_vulkan= ac_cv_lib_soname_MoltenVK=libMoltenVK.dylib \
    --enable-archs=i386,x86_64 --disable-tests --without-x --without-freetype --without-gnutls \
    --without-gstreamer --without-sdl --without-opencl --without-pcap --without-cups --without-capi \
    --without-inotify --without-krb5 --without-netapi --without-usb --without-v4l2 --without-pulse \
    --without-alsa --without-oss --without-coreaudio --without-opengl --without-ffmpeg --without-gphoto \
    --without-sane --without-udev --without-dbus --without-fontconfig --without-gssapi --without-wayland)
fi

# Recent clang cannot compile dlls/ntdll/unix/signal_x86_64.c from this tree. winemac.so only links
# against ntdll.so, so link it against the engine's prebuilt ntdll.so instead of building ours.
fetch "$SIKARUGIR_ENGINE_URL" "$DOWNLOADS/${SIKARUGIR_ENGINE_URL:t}" "$SIKARUGIR_ENGINE_SHA256"
mkdir -p "$OBJ/dlls/ntdll"
tar -xJf "$DOWNLOADS/${SIKARUGIR_ENGINE_URL:t}" -O wswine.bundle/lib/wine/x86_64-unix/ntdll.so > "$OBJ/dlls/ntdll/ntdll.so"
touch "$OBJ/dlls/ntdll/ntdll.so"

export PATH="$BREW/opt/bison/bin:$BREW/opt/flex/bin:$BREW/bin:$PATH"
# -o: treat the engine's ntdll.so as up to date, never rebuild it.
make -C "$OBJ" -j"$(sysctl -n hw.ncpu)" -o dlls/ntdll/ntdll.so dlls/winemac.drv/winemac.so dlls/kernelbase/x86_64-windows/kernelbase.dll

mkdir -p "$OUT/wine/x86_64-unix" "$OUT/wine/x86_64-windows"
cp "$OBJ/dlls/winemac.drv/winemac.so" "$OUT/wine/x86_64-unix/"
codesign -f -s - -i winemac.patched "$OUT/wine/x86_64-unix/winemac.so"
cp "$OBJ/dlls/kernelbase/x86_64-windows/kernelbase.dll" "$OUT/wine/x86_64-windows/"
"$BREW/opt/mingw-w64/toolchain-x86_64/bin/x86_64-w64-mingw32-strip" --strip-debug "$OUT/wine/x86_64-windows/kernelbase.dll"
print "==> $OUT/wine"
