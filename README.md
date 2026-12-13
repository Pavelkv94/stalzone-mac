# STALZONE on Apple Silicon Macs

[Русская версия](README.ru.md)

Scripts and patches to play **STALZONE** (formerly STALCRAFT, by EXBO) on an Apple Silicon Mac,
using only open-source components: Wine, Mesa (Zink) and KosmicKrisp (Vulkan on Metal).

This is a fan project. It is not affiliated with or endorsed by EXBO, CodeWeavers, Epic Games or Apple.
The game, the launcher and the anti-cheat are **not modified and not bypassed**. The scripts only
prepare a Windows environment around them. You log in to your own account yourself.

## Status

| What | State |
|---|---|
| EXBO launcher (login, download, updates) | ✅ works |
| EXENS anti-cheat | ✅ works |
| Classic client (OpenGL) | ✅ playable: about 35–40 FPS on medium settings (MacBook Air M5) |
| New client (DX12 / Vulkan) | ❌ blocked: Easy Anti-Cheat refuses to run under Wine on macOS. Only EXBO and Epic can change this |

Tested on one machine: MacBook Air M5, 24 GB, macOS 27.0.1, Russian region (stalzone.net).
Other Macs and macOS versions are untested. Reports are welcome.

Known issues:
- A short FPS drop about every 10 seconds, and pauses while the world loads. Both come from running
  the game's Java code under Rosetta 2; details were reported to EXBO.
- New objects can appear a moment late: shaders are compiled in the background instead of freezing
  the frame.
- Medium settings with an FPS limit of about 45 give the smoothest result.

## Requirements

- Apple Silicon Mac, macOS 26 or newer (the graphics driver needs Metal 4)
- Rosetta 2: `softwareupdate --install-rosetta`
- About 60 GB of free disk space (the game itself is about 50 GB)

## Install

```bash
git clone https://github.com/Pavelkv94/stalzone-mac.git
cd stalzone-mac
./stalzone install
```

`install` downloads our prebuilt files from [Releases](../../releases) and checks their SHA-256.
To use files you built yourself ([docs/BUILD.md](docs/BUILD.md)): `./stalzone install --artifacts dist/stalzone-mac-artifacts-<version>.tar.gz`.

`install` does the following, all inside `~/Games/stalzone-mac` (change with `STALZONE_HOME=...`):
1. Downloads the [Sikarugir](https://github.com/Sikarugir-App) wrapper and its Wine engine built from
   CodeWeavers' open-source CrossOver 24.0.7 code, and checks their SHA-256.
2. Downloads and installs our builds: two patched Wine files, Mesa for Windows (OpenGL on Vulkan) and the
   KosmicKrisp Vulkan driver.
3. Creates a Wine prefix and sets the graphics options in its registry.
4. Downloads the official EXBO installer from stalzone.net and starts it. Finish it in its window.

## Play

```bash
./stalzone play
```

In the launcher choose **Play → OpenGL**. After you are in the game you can run
`./stalzone close-launcher` to free about 40% of a CPU core (the game and anti-cheat keep running).

Other commands: `./stalzone stop`, `./stalzone doctor`, `./stalzone help`.

## How it works

```
stalzone.exe (Java, OpenGL 3.3)
  → Mesa 26.3.1 WGL + Zink (OpenGL on Vulkan), Windows DLLs in the prefix, used only by the game
  → winevulkan → KosmicKrisp (Vulkan 1.4 on Metal), x86_64 build of the phorus-group/mesa fork
  → Metal → Apple GPU
Wine: Sikarugir CX 24.0.7 engine + our winemac.so and kernelbase.dll; x86 code runs under Rosetta 2
```

What our patches fix:
- `patches/wine/0003`: the EXBO launcher window never appeared (layered windows were not shown).
- `patches/wine/0004`: the game failed with "entry point free could not be located in api-ms-win-crt-heap".
- `patches/kosmickrisp` ("flow" variant): geometry artifacts (precise vertex math), a crash when the
  visibility query table overflowed, and several performance changes.
- `patches/mesa/0007`: shaders are built in the background instead of stalling the frame.

### Privacy note

The EXBO launcher writes its whole process environment into its log file. If Wine inherited your
terminal environment, any API keys or tokens you keep there would end up in that log. That is why
all Wine commands go through `lib/winec`, which starts Wine with a minimal clean environment.

## License

Our scripts are under the MIT license ([LICENSE](LICENSE)). Patches to Wine are under Wine's
LGPL-2.1-or-later; patches to Mesa follow Mesa's licenses. See [THIRD-PARTY.md](THIRD-PARTY.md).
STALZONE, STALCRAFT and EXBO are trademarks of their owners.
