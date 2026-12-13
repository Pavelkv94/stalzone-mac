#!/bin/zsh
# Build the Vulkan driver: KosmicKrisp (Mesa's Vulkan-on-Metal driver) for x86_64, from the
# phorus-group/mesa fork (it has VK_EXT_transform_feedback, which Zink needs for OpenGL 3.3),
# using Gcenx's CMake wrapper. Then build the tuned "flow" variant on top of that tree with
# patches/kosmickrisp/build.py:
#   - precise vertex math in Metal (removes the geometry artifacts seen with fast math)
#   - separate buffers for visibility queries when the shared table overflows (fixes a crash)
#   - batched query writes, reused depth states, flat varyings from the first vertex (KK_FLAT_FIRST)
#   - direct GPU polling, an on-disk shader cache and timing counters
# Needs: Command Line Tools with the macOS 26+ SDK (Metal 4), and Homebrew packages from docs/BUILD.md.
# Output: $OUT/kosmickrisp/{libvulkan_kosmickrisp.dylib,kosmickrisp_mesa_icd.json}
set -euo pipefail
source "${0:A:h}/common.sh"
GCENX_URL="https://github.com/Gcenx/mesa-kosmickrisp.git"
GCENX_COMMIT="89621426a2390cf94f07187cd99a3d158d4295f5"
PHORUS_URL="https://github.com/phorus-group/mesa.git"
PHORUS_COMMIT="350f602222f24021bf3815326aa85dc0db7fd865"
WRAP="$BUILD/gcenx-kosmickrisp"
FORK="$BUILD/phorus-mesa"
VENV="$BUILD/venv-mesa"

checkout() {  # checkout URL COMMIT DIR
  [[ -d "$3/.git" ]] || { mkdir -p "$3"; git -C "$3" init -q; git -C "$3" remote add origin "$1"; }
  git -C "$3" fetch -q --depth 1 origin "$2"
  git -C "$3" checkout -q --detach FETCH_HEAD
}
checkout "$PHORUS_URL" "$PHORUS_COMMIT" "$FORK"
checkout "$GCENX_URL" "$GCENX_COMMIT" "$WRAP"
rm -rf "$WRAP/externals/mesa"
mkdir -p "$WRAP/externals"
ln -s "$FORK" "$WRAP/externals/mesa"

if [[ ! -d "$VENV" ]]; then
  python3 -m venv "$VENV"
  "$VENV/bin/pip" install --quiet mako packaging pyyaml
fi
# Use the system clang with the current SDK: Homebrew clang picks an older SDK without Metal 4.
export PATH="$VENV/bin:/usr/bin:/bin:/usr/sbin:/sbin:$BREW/bin"
export SDKROOT="$(xcrun --show-sdk-path)"
cmake -S "$WRAP" -B "$WRAP/build-x86_64" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=x86_64
cmake --build "$WRAP/build-x86_64"

base="$WRAP/build-x86_64/outputs"
[[ -f "$base/kosmickrisp_mesa_icd.json" ]] || { print "KosmicKrisp build produced no ICD manifest" >&2; exit 1; }
KK_MESA_BUILD="$WRAP/build-x86_64/externals/mesa/build-target" KK_BASE_ICD="$base" KK_OUT_ROOT="$BUILD/kk-variants" \
  python3 -B "$PATCHES/kosmickrisp/build.py" --flow

rm -rf "$OUT/kosmickrisp"; mkdir -p "$OUT/kosmickrisp"
cp "$BUILD/kk-variants/flow/libvulkan_kosmickrisp.dylib" "$BUILD/kk-variants/flow/kosmickrisp_mesa_icd.json" "$OUT/kosmickrisp/"
codesign --verify "$OUT/kosmickrisp/libvulkan_kosmickrisp.dylib"
print "==> $OUT/kosmickrisp"
