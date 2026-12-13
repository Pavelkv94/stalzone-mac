# Building the release files from source

`./stalzone install` needs an archive with our builds (`stalzone-mac-artifacts-<version>.tar.gz`).
You can download it from Releases or build it yourself with the scripts in `build/`.
Sources and build trees go to `~/Games/stalzone-mac/build` (`STALZONE_BUILD=...` to change).

## Tools

- Command Line Tools for Xcode with the **macOS 26 SDK or newer** (KosmicKrisp needs Metal 4 headers).
  Check: `xcrun --show-sdk-version`.
- Homebrew packages:

```bash
brew install cmake meson ninja pkgconf bison flex llvm mingw-w64 libclc spirv-llvm-translator spirv-tools python
```

The Python packages Mesa needs (mako, packaging, pyyaml) are installed into a private venv by the scripts.

## Build

```bash
build/build-all.sh          # or one by one: build/wine.sh, build/mesa.sh, build/kosmickrisp.sh
build/package.sh 0.1.0      # writes dist/stalzone-mac-artifacts-0.1.0.tar.gz
./stalzone install --artifacts dist/stalzone-mac-artifacts-0.1.0.tar.gz
```

| Script | Builds | Notes |
|---|---|---|
| `build/wine.sh` | `winemac.so`, `kernelbase.dll` | CrossOver 24.0.7 sources + `patches/wine`. Only these two files are rebuilt. A full Wine build is not possible with recent clang (`ntdll/unix/signal_x86_64.c`), so `winemac.so` links against the engine's prebuilt `ntdll.so`. Do not replace `ntdll.dll`: a rebuilt one is incompatible with the engine. |
| `build/mesa.sh` | `opengl32.dll`, `libgallium_wgl.dll` | Mesa 26.3.1, Zink only, cross-compiled with Homebrew clang + mingw-w64 (real Windows TLS instead of emutls). |
| `build/kosmickrisp.sh` | `libvulkan_kosmickrisp.dylib` + ICD manifest | phorus-group/mesa via Gcenx's wrapper, then `patches/kosmickrisp/build.py --flow` recompiles a few files with our changes and relinks. Uses the system clang: Homebrew clang picks an older SDK. |

Rebuilt files are functionally the same as the release ones but not byte-identical (timestamps, signatures).

## Patches

| Patch | What it does | Needed |
|---|---|---|
| `wine/0003` | Show a layered window after its first `UpdateLayeredWindow` | yes: otherwise the EXBO launcher window is invisible |
| `wine/0004` | `GetModuleHandleEx` falls back to an already loaded api-set host | yes: otherwise `jvm.dll` fails to load |
| `mesa/0001` | glthread for WGL | opt-in, off |
| `mesa/0002` | Zink fence wait fast path | on |
| `mesa/0003`–`0006` | Statistics, frame CSV, GL timing | opt-in (`STALZONE_MESA_STATS`, ...), off |
| `mesa/0007` | Zink builds missing pipelines in the background (`ZINK_ASYNC_PIPELINES=1`) | on |
| `kosmickrisp/*` | "flow" variant of KosmicKrisp, see the header of `build/kosmickrisp.sh` | yes |

## Graphics settings

`stalzone install` writes these to the prefix registry:

| Key | Value | Why |
|---|---|---|
| `HKLM\...\Session Manager\Environment` `GALLIUM_DRIVER` | `zink` | OpenGL on Vulkan instead of the CPU renderer |
| same, `MESA_GL_VERSION_OVERRIDE` / `MESA_GLSL_VERSION_OVERRIDE` | `3.3COMPAT` / `330` | the game needs an OpenGL 3.3 compatibility context |
| same, `force_glsl_extensions_warn` | `true` | the game's `mcsa` model shader indexes sampler arrays dynamically |
| `HKCU\Environment` `GALLIUM_DRIVER` | `zink` | HKCU overrides HKLM |
| `AppDefaults\stalzone.exe` and `stalzonew.exe` `DllOverrides` | `opengl32=native` | our Mesa only for the game, not for the launcher |

The HKLM part matters: the game is started by the EXENS service, which does not see `HKCU\Environment`.

`stalzone play` sets these for the macOS side of Wine: `VK_DRIVER_FILES` (KosmicKrisp), `KK_DIRECT_POLL=1`,
`KK_LOCAL_CACHE=1` with `MESA_SHADER_CACHE_DIR`, `KK_FLAT_FIRST=1`, `ZINK_ASYNC_PIPELINES=1`.
Extra variables for experiments: `STALZONE_EXTRA_ENV="NAME=value ..." ./stalzone play`.
