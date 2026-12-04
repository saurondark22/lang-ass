# lang-ass

![lang-ass wordmark beside a text and waveform symbol](assets/lang-ass-banner.webp)

Offline desktop language assistant for KDE Plasma on Wayland.

## Build and install

Run the command for your platform from the repository root as your normal user, without `sudo`. The installer adds missing system packages, builds the app and CPU text worker, installs the app and private runtimes under `~/.local`, and registers **Lang Ass** in your application menu. The first run needs internet access. If packages are missing, `pacman` will ask before installing them and updating the system.

### Linux

On x86-64 Arch Linux or an Arch-based distribution:

```bash
bash ./install.sh
```

### Windows

Windows can compile the **Linux** app in x86-64 Arch Linux under WSL 2. There is no native Windows build, and WSLg is not a supported runtime for the KDE tray or global shortcuts. If Arch is not installed in WSL yet, run `wsl --install -d archlinux` in PowerShell and finish its first-run setup. Then, in PowerShell from the repository root:

```powershell
wsl.exe --distribution archlinux --exec bash ./install.sh
```

## Run on KDE Wayland

Quit any older Lang Ass tray instance, then open **Lang Ass** from the application menu. The launcher uses `~/.local/bin/lang-ass` and does not depend on the checkout or `PATH`. Re-running the installer replaces the old launcher without changing shortcut bindings. Download the models you need in **Settings > Model Setup**; the installer does not download model assets.

Mode shortcuts attempt to copy selected text before opening the picker using an existing `ydotool` setup and `wl-clipboard`. If the helpers are unavailable, the picker accepts manual input without requesting Remote Desktop permission. Captured Proofread and Rewrite results can overwrite the clipboard and paste into the currently focused field; clipboard history and sync can retain the text. Tray actions take manual input instead.

For desktop registration and smoke checks, see [project memory](project-memory.md#kde-wayland-smoke).
