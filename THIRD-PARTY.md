# Third-party components

| Component | Where it comes from | How we use it | License |
|---|---|---|---|
| Sikarugir wrapper template 1.0.30 | https://github.com/Sikarugir-App/Template (release v1.0) | downloaded by `stalzone install`, checked by SHA-256, not redistributed | see the upstream project |
| Sikarugir engine WS12WineCX24.0.7_7 (Wine 9.0 from CrossOver 24.0.7 sources) | https://github.com/Sikarugir-App/Engines (release v1.0) | downloaded by `stalzone install`, checked by SHA-256, not redistributed | Wine: LGPL-2.1-or-later |
| CrossOver 24.0.7 open-source code | https://media.codeweavers.com/pub/crossover/source/ | `build/wine.sh` rebuilds winemac.so and kernelbase.dll with `patches/wine` | LGPL-2.1-or-later |
| Mesa 26.3.1 | https://archive.mesa3d.org/ | `build/mesa.sh` builds opengl32.dll and libgallium_wgl.dll (WGL + Zink) with `patches/mesa` | MIT and others |
| phorus-group/mesa (KosmicKrisp with transform feedback) | https://github.com/phorus-group/mesa, commit 350f602222f24021bf3815326aa85dc0db7fd865 | `build/kosmickrisp.sh` builds the Vulkan driver, then the "flow" variant with `patches/kosmickrisp` | MIT and others |
| Gcenx/mesa-kosmickrisp | https://github.com/Gcenx/mesa-kosmickrisp, commit 89621426a2390cf94f07187cd99a3d158d4295f5 | CMake wrapper used to build KosmicKrisp for x86_64 | MIT |
| mingw-w64 winpthreads | Homebrew `mingw-w64` | libwinpthread-1.dll, needed by our Mesa DLLs | MIT / ZPL-2.1 |
| EXBO launcher, STALZONE, EXENS | https://stalzone.net | downloaded by `stalzone install` from the official site and installed by the official installer; never modified or redistributed | proprietary |

License texts for everything we ship in the release archive are in `licenses/`.
"CrossOver" is a trademark of CodeWeavers; this project is not a CrossOver product.
