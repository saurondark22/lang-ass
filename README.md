# lang-ass

![lang-ass wordmark beside a text and waveform symbol](assets/lang-ass-banner.webp)

Offline desktop language assistant for KDE Plasma on Wayland.

## Build and install

Run the command for your platform from the repository root. The installer adds missing system packages, builds the app and CPU text worker, and stages the private speech runtime in `build/install/`. The first run needs internet access. If packages are missing, `pacman` will ask before installing them and updating the system.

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

```bash
./build/install/bin/lang-ass
```

Keep `build/install/bin/` and `build/install/libexec/` together. The installer does not register the desktop entry or change shortcut bindings. Download the models you need in **Settings > Model Setup**; the build does not download model assets.

For desktop registration and smoke checks, see [project memory](project-memory.md#kde-wayland-smoke).
