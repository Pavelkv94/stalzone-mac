# Troubleshooting

Start with `./stalzone doctor`: it lists what is installed and what is missing.

| Problem | What to do |
|---|---|
| "Rosetta 2 is not installed" | `softwareupdate --install-rosetta` |
| The EXBO launcher window does not appear | The patched `winemac.so` is missing. `./stalzone doctor` should show "patched winemac.so"; reinstall the artifacts with `./stalzone install --artifacts ...` |
| The game fails with "entry point free could not be located in api-ms-win-crt-heap-l1-1-0.dll" | The patched `kernelbase.dll` is missing, same fix as above |
| The installer finished but `install` says the launcher was not found | Run `./stalzone install --artifacts ...` again: finished steps are skipped and the installer starts again. If it still fails, open an issue |
| Black screen or a very old OpenGL version in the game log | Check that you chose **Play → OpenGL** and that `./stalzone doctor` shows the Mesa DLLs and "Zink set in registry" |
| Broken geometry (stretched black shapes) | You are not using our KosmicKrisp build. `./stalzone doctor` must show "KosmicKrisp driver"; always start with `./stalzone play` |
| "Running under Wine on MacOS which is currently unsupported" | You chose the new DX12/Vulkan client. It cannot run on Mac (Easy Anti-Cheat). Choose OpenGL |
| The launcher started by itself after installation | Close it and start with `./stalzone play`, otherwise the graphics driver settings are missing |

## Logs

- `~/Games/stalzone-mac/logs/play-*.log`: graphics lines only (driver, FPS summaries, crashes). Safe to share.
- Game log: `prefix/drive_c/users/<you>/AppData/Roaming/EXBO/runtime/stalcraft/logs/client.log`.
- The EXBO launcher keeps its own logs in `AppData/Roaming/EXBO`. They contain your Mac user name,
  folder paths and account details. Read them before sharing.

## Starting over

`./stalzone stop`, then delete `~/Games/stalzone-mac` (or only its `prefix` folder to keep the downloads).
The game is inside the prefix, so deleting the prefix deletes the game files too.
