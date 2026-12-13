# Shared settings for stalzone-mac scripts. Source it; do not run it.
# Everything lives under STALZONE_HOME (default ~/Games/stalzone-mac).

STALZONE_HOME="${STALZONE_HOME:-$HOME/Games/stalzone-mac}"
STALZONE_REPO="${${(%):-%x}:A:h:h}"

RUNNER="$STALZONE_HOME/StalzoneWine.app"
FRAMEWORKS="$RUNNER/Contents/Frameworks"
WINE_BIN="$FRAMEWORKS/wswine.bundle/bin"
WINE_LIB="$FRAMEWORKS/wswine.bundle/lib/wine"
KK_DIR="$STALZONE_HOME/kosmickrisp"
KK_ICD="$KK_DIR/kosmickrisp_mesa_icd.json"
MESA_DIR="$STALZONE_HOME/mesa"
SHADER_CACHE="$STALZONE_HOME/shader-cache"
DOWNLOADS="$STALZONE_HOME/downloads"
LOG_DIR="$STALZONE_HOME/logs"
export WINEPREFIX="${WINEPREFIX:-$STALZONE_HOME/prefix}"

WINEC="$STALZONE_REPO/lib/winec"

# Upstream downloads. The build of Wine we use is the Sikarugir wrapper template plus the
# Sikarugir CX 24.0.7 engine (Wine built from CodeWeavers' open-source CrossOver 24.0.7 code).
SIKARUGIR_TEMPLATE_URL="https://github.com/Sikarugir-App/Template/releases/download/v1.0/Template-1.0.30.tar.xz"
SIKARUGIR_TEMPLATE_SHA256="addfb59e7eebf19a8a5cd119f968c73c6ab81ef0b3f6b47d4ebc74383e920eca"
SIKARUGIR_ENGINE_URL="https://github.com/Sikarugir-App/Engines/releases/download/v1.0/WS12WineCX24.0.7_7.tar.xz"
SIKARUGIR_ENGINE_SHA256="203f9e9fd6c2cc77e6525d798a434ced326145db34a356355e05659d3445fd1c"
# Official EXBO launcher installer for the Russian region (stalzone.net). It changes over time,
# so it is not pinned by hash.
EXBO_INSTALLER_URL="${EXBO_INSTALLER_URL:-https://stalzone.net/EXBO_Setup_ru.exe}"

# Our prebuilt files (GitHub release), used by `stalzone install` when no --artifacts is given.
ARTIFACTS_URL="https://github.com/Pavelkv94/stalzone-mac/releases/download/v0.1.0/stalzone-mac-artifacts-0.1.0.tar.gz"
ARTIFACTS_SHA256="683f9692f510988b6abc97b634bd6bd3253d43c33b313eebb8ccc38a8b82820e"

say()  { print -r -- "==> $*"; }
warn() { print -r -- "warning: $*" >&2; }
die()  { print -r -- "error: $*" >&2; exit 1; }

# Directory of the EXBO launcher inside the prefix (empty if not installed yet).
exbo_dir() {
  local d
  for d in "$WINEPREFIX"/drive_c/users/*/AppData/Roaming/EXBO(N/); do
    [[ -f "$d/java/bin/ExboLauncher.exe" ]] && { print -r -- "${d%/}"; return 0; }
  done
  return 1
}

# Environment for the macOS side of Wine: Vulkan driver (KosmicKrisp) and its options.
# These are the settings of the tested "flow" profile.
play_env() {
  mkdir -p "$SHADER_CACHE" && chmod 700 "$SHADER_CACHE"
  export WINEC_ENV="VK_DRIVER_FILES=$KK_ICD VK_ICD_FILENAMES=$KK_ICD KK_DIRECT_POLL=1 KK_LOCAL_CACHE=1 MESA_SHADER_CACHE_DIR=$SHADER_CACHE MESA_SHADER_CACHE_MAX_SIZE=256M KK_FLAT_FIRST=1 ZINK_ASYNC_PIPELINES=1${STALZONE_EXTRA_ENV:+ $STALZONE_EXTRA_ENV}"
}
