# Shared by the build scripts. Source it.
source "${${(%):-%x}:A:h}/../lib/env.sh"
BUILD="${STALZONE_BUILD:-$STALZONE_HOME/build}"   # sources and build trees
OUT="$BUILD/out"                                  # finished files, packed by package.sh
PATCHES="$STALZONE_REPO/patches"
BREW="$(brew --prefix 2>/dev/null || echo /opt/homebrew)"
mkdir -p "$BUILD" "$OUT" "$DOWNLOADS"

fetch() {  # fetch URL FILE SHA256
  local url=$1 file=$2 want=$3
  if [[ ! -f "$file" || "$(shasum -a 256 "$file" | awk '{print $1}')" != "$want" ]]; then
    print "==> downloading ${url:t}"
    curl -fL --retry 3 --progress-bar -o "$file.part" "$url"
    [[ "$(shasum -a 256 "$file.part" | awk '{print $1}')" == "$want" ]] || { rm -f "$file.part"; print "checksum mismatch: ${url:t}" >&2; exit 1; }
    mv "$file.part" "$file"
  fi
}
