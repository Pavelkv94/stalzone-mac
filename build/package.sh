#!/bin/zsh
# Pack the built files from $OUT into stalzone-mac-artifacts-<version>.tar.gz for GitHub Releases.
# `./stalzone install --artifacts <file>` installs exactly this archive.
#   build/package.sh <version>          e.g. build/package.sh 0.1.0
set -euo pipefail
source "${0:A:h}/common.sh"
version=${1:?usage: build/package.sh <version>}
need=(wine/x86_64-unix/winemac.so wine/x86_64-windows/kernelbase.dll
      kosmickrisp/libvulkan_kosmickrisp.dylib kosmickrisp/kosmickrisp_mesa_icd.json
      mesa/opengl32.dll mesa/libgallium_wgl.dll mesa/libwinpthread-1.dll)
for f in $need; do [[ -f "$OUT/$f" ]] || { print "missing $OUT/$f (run build/build-all.sh)" >&2; exit 1; }; done
codesign --verify "$OUT/kosmickrisp/libvulkan_kosmickrisp.dylib"

stage=$(mktemp -d "$BUILD/.pkg.XXXXXX")
a="$stage/stalzone-mac-artifacts"
mkdir -p "$a"
for f in $need; do mkdir -p "$a/${f:h}"; cp -p "$OUT/$f" "$a/$f"; done
# Build paths embedded in the binaries (debug info, assert messages) contain the builder's macOS
# user name. Replace it with x's of the same length (no offsets change) and re-sign Mach-O files.
python3 - "$a" "$USER" <<'PY'
import pathlib, subprocess, sys
root, user = pathlib.Path(sys.argv[1]), sys.argv[2].encode()
for f in sorted(p for p in root.rglob("*") if p.is_file()):
    data = f.read_bytes()
    if user not in data:
        continue
    f.write_bytes(data.replace(user, b"x" * len(user)))
    if data[:4] in (b"\xcf\xfa\xed\xfe", b"\xca\xfe\xba\xbe"):
        info = subprocess.run(["codesign", "-dv", str(f)], capture_output=True, text=True).stderr
        ident = next((l.split("=", 1)[1] for l in info.splitlines() if l.startswith("Identifier=")), None)
        cmd = ["codesign", "-f", "-s", "-"] + (["-i", ident] if ident else []) + [str(f)]
        subprocess.run(cmd, check=True, capture_output=True)
    print(f"scrubbed user name from {f.relative_to(root)}")
PY
if LC_ALL=C grep -a -r -l -- "$USER" "$a"; then print "user name still present" >&2; exit 1; fi
codesign --verify "$a/kosmickrisp/libvulkan_kosmickrisp.dylib" "$a/wine/x86_64-unix/winemac.so"
cp -R "$STALZONE_REPO/licenses" "$a/LICENSES"
commit=$(git -C "$STALZONE_REPO" rev-parse --short HEAD 2>/dev/null || echo unknown)
print -r -- "$version ($commit)" > "$a/VERSION"
cat > "$a/SOURCES.md" <<EOF
# Sources of the files in this archive (version $version, repository commit $commit)

All files were built by the scripts in build/ of the stalzone-mac repository at that commit.
Modified files carry the changes listed in patches/ of that repository.

| File | Built from | License |
|---|---|---|
| wine/x86_64-unix/winemac.so, wine/x86_64-windows/kernelbase.dll | CrossOver 24.0.7 open-source Wine (https://media.codeweavers.com/pub/crossover/source/crossover-sources-24.0.7.tar.gz) + patches/wine/0003, 0004 | LGPL-2.1-or-later (LICENSES/wine-LGPL-2.1.txt) |
| mesa/opengl32.dll, mesa/libgallium_wgl.dll | Mesa 26.3.1 (https://archive.mesa3d.org/mesa-26.3.1.tar.xz) + patches/mesa/0001-0007 | MIT and others (LICENSES/mesa-license.rst, LICENSES/mesa-MIT.txt) |
| mesa/libwinpthread-1.dll | mingw-w64 winpthreads, unmodified, from Homebrew mingw-w64 | MIT / ZPL-2.1 (LICENSES/mingw-w64-COPYING.txt) |
| kosmickrisp/* | phorus-group/mesa commit 350f602222f24021bf3815326aa85dc0db7fd865 built with Gcenx/mesa-kosmickrisp commit 89621426a2390cf94f07187cd99a3d158d4295f5 + patches/kosmickrisp (flow variant) | MIT and others (LICENSES/mesa-license.rst) |

The corresponding source code is the upstream archives and commits above plus the patches in
this repository. The modified Wine sources can also be requested by opening an issue.
EOF
(cd "$a" && find . -type f ! -name SHA256SUMS | sort | sed 's|^\./||' | xargs shasum -a 256 > SHA256SUMS)
dest="$STALZONE_REPO/dist/stalzone-mac-artifacts-$version.tar.gz"
mkdir -p "${dest:h}"
tar -czf "$dest" -C "$stage" stalzone-mac-artifacts
rm -rf "$stage"
shasum -a 256 "$dest"
