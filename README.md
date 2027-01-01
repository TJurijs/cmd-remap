# Cmd Remap

Use the key next to the space bar for familiar shortcuts on Windows. If your keyboard sends **Left Alt** when you press **⌘**, Cmd Remap makes it act as **Ctrl**.

**[Download the Windows x64 installer](https://github.com/TJurijs/cmd-remap/releases/download/v1.0.1/CmdRemap-1.0.1-x64.msi)** · [Portable EXE](https://github.com/TJurijs/cmd-remap/releases/latest/download/CmdRemap.exe) · [Releases and checksums](https://github.com/TJurijs/cmd-remap/releases)

<img src="assets/all.png" width="320" alt="All keys mode with optional Alt+Tab and Alt+F4 exceptions"> <img src="assets/selected.png" width="320" alt="Selected keys mode with a compact keyboard for picking letters">

## Get started

1. If PowerToys Keyboard Manager or another remapper already handles Left Alt, turn off the overlapping mappings or pause that remapper.
2. Double-click the MSI. Setup opens the **Cmd Remap** panel after installation. Alternatively, save the portable EXE somewhere permanent and open it directly. The downloads are unsigned, so Windows may show an unknown publisher warning.
3. Try **⌘+C**, **⌘+V** and **⌘+Z**. **⌘+Tab** sends **Ctrl+Tab**, which switches tabs in most browsers.

Click the **⌘ tray icon** to change settings. Turn on **Start with Windows** above **Quit** to have the app run quietly at sign-in. Click outside the panel or press Escape to dismiss it.

**No tray icon?** Open **Start → Cmd Remap** to start the app or reopen its panel. Check the hidden icons under **^** by the clock. The original v1.0.0 installer, silent installs and elevated installs require a manual first launch. Quit any running copy before upgrading.

| Setting | What it does |
| --- | --- |
| Top switch | Pause or resume remapping. The tray icon changes when paused. |
| All keys | Left Alt acts as Ctrl, including with Shift, Tab and mouse clicks. Both Ctrl keys and Right Alt stay available. |
| Keep Alt + Tab | Switch apps with Left Alt+Tab. Off by default. |
| Keep Alt + F4 | Close the active window with Left Alt+F4. Off by default. |
| Selected keys | Use Ctrl for the highlighted letters only. Click a letter to toggle it. Reset restores A, C, F, H, P, S, V, X, Y and Z. |
| Start with Windows | Launch quietly at sign-in. Off by default. |
| Quit | Restore normal input and close the app. |

## How it works

Cmd Remap is a single native Windows 10/11 x64 executable. It uses a [Windows keyboard hook](https://learn.microsoft.com/windows/win32/winmsg/lowlevelkeyboardproc) and [SendInput](https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-sendinput). It runs in your desktop session and applies to **all connected keyboards**. Applications running as administrator, secure prompts and software that reads raw keyboard input may not accept the remap.

The app does not log keystrokes or send network requests. There is no driver, Windows service or background updater. Only the settings are saved, under `HKCU\Software\CmdRemap`. Automatic startup uses a shortcut in your personal Startup folder.

To uninstall, quit from the tray and remove **Cmd Remap** in Windows Settings → Apps. For the portable version, turn off **Start with Windows** before moving or deleting the EXE.

## Build and test

On Windows x64, put [Zig 0.14.1](https://ziglang.org/download/0.14.1/zig-x86_64-windows-0.14.1.zip) on your PATH, then run the following in PowerShell.

```powershell
./build.ps1
```

The script runs the keyboard state tests with mock input, exercises the panel in a hidden window and builds `dist/CmdRemap.exe`. To supply a compiler path, add `-Zig C:\path\to\zig.exe`.

For the MSI, install a .NET runtime with the `dotnet` host (6 or later) on the build machine and run the release build.

```powershell
./build.ps1 -Release
```

This downloads a hash-checked WiX 5.0.2 package, validates the MSI, extracts and checks the embedded program, then writes the installer and `SHA256SUMS.txt` to `dist`. Windows Installer validation needs access to the Windows Installer service. The [Windows workflow](.github/workflows/windows.yml) also installs and uninstalls the MSI on a disposable runner.

For a new release, update the version in `src/version.h` and `src/app.manifest`, rebuild, and publish the three files from `dist` under a matching version tag. Each distributed installer version must be unique.
