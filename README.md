# Tearaway Native

A native PC port of Tearaway Unfolded for PlayStation 4 (PS4), targeting Windows.

<p align="center"><a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a></p>

The original PS4 x86-64 game runs through replacement system libraries and a Vulkan renderer derived from shadPS4. Bring the game files from your own copy of Tearaway Unfolded 1.04.

## What's new in v0.2.0

- **Internal resolution.** Choose 1080p, 1440p or native 4K (3840×2160) in 16:9. The game and HUD use the selected resolution. Higher presets also reserve more graphics memory for render targets, including in experimental 21:9. New profiles start at 1080p and 60 FPS.
- **Up to 120 FPS (Highly Experimental).** The new gameplay target uses elapsed time for physics and animated textures. Atoi and Iota now keep their original 1.20-second animation loop on the messenger stamps at both 60 and 120 FPS. We recommend 60 FPS for a playthrough.
- **Fewer first-visit shader stalls.** The first launch with an empty cache now prepares 30 additional shader variants and 28 additional Vulkan pipelines encountered on the route to the Monoliths campfire. The USA 1.04 copy now gets the same preparation as the EU copy. In a native 4K/60 test on an RTX 3080 Ti, the longest frame when opening the journal dropped from 905 ms to 329 ms.
- **Timing diagnostics.** Press **F3** when movement or an animation looks too fast or too slow. The exported report includes the mark and recent frame timings. Repeated identical video and GPU queue messages are logged once until their values change. [Reporting a timing issue](#troubleshooting)

The native 4K checks cover the messenger stamps and the Monoliths campfire on an RTX 3080 Ti. At the EU campfire, 30-second samples averaged 60.0 FPS at rest and 59.7 FPS with the Guiding Light. The latter included an 84 ms frame. Performance later in the campaign still needs testing.

[Windows v0.2.0 release notes](docs/releases/v0.2.0.md)

## Play it

You need Windows 10 version 1903 or later, an x64 CPU with AVX and LZCNT, and a Vulkan 1.3 graphics driver.

1. Extract the Windows ZIP from the [latest release](https://github.com/sumeriangod/tearaway-native/releases/latest) and open `tearaway.exe`.
2. Choose **Play → Install game…** and select a supported copy.
3. When the launcher shows **Ready to play**, select **Play**.

| PS4 copy | Supported input |
| --- | --- |
| Europe 1.04 (CUSA00562) | Complete PKG or complete extracted game folder |
| USA 1.04 (CUSA01607) | Complete extracted game folder |

An extracted folder must contain `eboot.bin`, `sce_module`, and `sce_sys`. With both versions installed, select the active one on the **Play** page. [Supported copies](docs/GAME_BUILDS.md)

The ZIP includes `recomplauncher.json`. RecompLauncher accepts the same inputs and keeps setup files, settings, and saves in its assigned data folder. [RecompLauncher integration](docs/release.md#recomplauncher)

## Controls

Press **F1** or **L3 + R3** to open the PC options in game. Choose **Gameplay → Exit to Desktop** to quit. **F11** toggles fullscreen.

| Action | Control |
| --- | --- |
| Aim the Guiding Light | Hold the **right mouse button** and move the mouse whenever the game enables the light. On a pad, hold a trigger and aim with motion controls or the right stick. |
| Press the touchpad on Xbox | Press **Back** on Xbox 360 or **View** on newer pads. |
| Swipe on Xbox | Hold **Back/View** and flick the **right stick** in the requested direction. Flick up for wind. Return the stick to center to repeat. |
| Swipe on PlayStation | Use the touch surface directly on a DualShock 4 or DualSense that SDL recognizes. |

To send just a swipe on Xbox, tilt the right stick before pressing **Back/View**. During messenger selection with a mouse, drag the stamp to the envelope and release the right button to place it.

Under **Controls → Controller prompts**, choose **Auto**, **Xbox**, or **PlayStation**. The setting applies on the next launch. **Auto** follows the controller assigned to player one, including during play. If Steam Input presents your PlayStation pad as Xbox, choose **PlayStation** to see the original symbols.

## Graphics and display

- **16:9** is the default. **21:9 Ultrawide** is experimental.
- **Graphics → Render resolution** sets the base resolution for the game and HUD on the next launch. In 16:9, choose **1080p** (default), **1440p**, or **4K (2160p)**. In experimental 21:9, these render at 2520×1080, 3360×1440, and 5040×2160. The launcher shows the selected dimensions. **Window size** sets the size of the window independently.
- **Gameplay → Gameplay frame rate** defaults to **60 FPS (Original)**, the recommended setting. **Up to 120 FPS (Highly Experimental)** takes effect after a restart. Performance varies with the scene, render resolution and GPU. Animation timing at 120 FPS has been checked in the opening scenes.
- **Presentation rate** controls how often frames reach the display. For up to 120 distinct frames per second, select **120 FPS** or higher here as well and use a display running at 120 Hz or higher. Presentation rates above the gameplay rate can repeat frames.
- **Render scale** reduces the resolution of the 3D scene and keeps the HUD at the game's output resolution. Changes to scale and anisotropic filtering apply after a restart.
- **SMAA** filters the finished image to smooth jagged edges.

| Upscaler | How it works |
| --- | --- |
| FSR 1 | Upscales a reduced 3D scene or adapts the image to a larger window at 100% render scale. |
| FSR 3.1 (Experimental) | Reconstructs the scene before the HUD using depth and optical flow. At 100% render scale it applies temporal antialiasing at native resolution. |
| DLSS Super Resolution (Experimental) | Offers Quality, Balanced, Performance, and Ultra Performance on compatible NVIDIA RTX GPUs. A preset selects the internal resolution. If DLSS is unavailable, the renderer uses FSR 3.1 and displays the active mode in the options. |

For DLSS, open **Graphics → Install DLSS**. The ZIP includes the `tearaway_dlss.dll` bridge. The launcher downloads `nvngx_dlss.dll` from NVIDIA, verifies its SHA-256 and signature, and keeps any existing copy before installing. Changes from the in-game DLSS menu apply after a restart. [NVIDIA DLSS runtime release](https://github.com/NVIDIA/DLSS/releases/tag/v310.9.16)

In `tearaway.ini`, `upscaler` uses `fsr3` for FSR 3.1 and `dlss`, `dlss_balanced`, `dlss_performance`, or `dlss_ultra_performance` for DLSS.

## Saves, language, and add-ons

- The EU and USA releases use `CUSA00562` and `CUSA01607` save folders in the selected profile. **About → Save backups** can back up or restore `savedata` while the game is closed. Restoring first backs up the current saves.
- Choose the language under **Gameplay → Game language**. The USA release keeps its own language setting and offers US English, Canadian French, Latin American Spanish, and Brazilian Portuguese.
- The **DLC** page imports the three extracted CUSA01607 add-ons for the active version. Add-ons load on the next game launch. [Importing add-ons](docs/DLC.md)
- **Trophies** shows the 35 trophies shared by both releases. The catalog follows the game language in Italian or English, with English as the fallback. Unlocks are shown in-game and recorded locally. A trophy key is optional and lets the launcher read the original text from the game's package.

## Troubleshooting

- If setup cannot identify your copy, check the region and version against the table above and select the complete PKG or extracted folder.
- If startup reports that Vulkan 1.3 is unavailable, check your graphics driver and the card selected under **Display → Graphics card**.
- **About → Export diagnostics** saves a local text report with session details and filtered personal data.
- If an animation or movement looks too fast or too slow, keep **About → Detailed logging** on. Press **F3** when you see it, then press it again to stop Visual Diagnostics. After quitting the game, choose **About → Export diagnostics** and attach `TearawayNative-diagnostics.txt` to your report with the chapter and what was moving. The report keeps the four most recent marks, their preceding timing samples and the last two minutes of samples.

## How it works

The launcher prepares a boot image from the installed game files. On the first run with an empty shader cache, the renderer prepares known shaders and pipelines for the active GPU using shader code from your EU or USA 1.04 copy. This includes effects used in the Monoliths and the journal. The renderer reuses existing caches and compiles missing variants as you play. [Paper scraps and flowers](docs/FOGLIETTI_E_FIORI.md)

## Building

Set up the MSYS2 CLANG64 toolchain with `tools\setup.ps1`, then run `tools\build.ps1`. For a development launch with an extracted EU copy, prepare the image and pass the same game path to the executable.

```powershell
python scripts/prepare_image.py "C:\Games\Tearaway\CUSA00562" --out build/image/CUSA00562-1.04
.\build\cmake\clang64\bin\tearaway.exe .\build\image\CUSA00562-1.04\boot.bin --app0 "C:\Games\Tearaway\CUSA00562" --user .\user --tear-game
```

Keep `content.bin` next to `boot.bin` and reuse the same `--user` path to continue a save. New profiles use `tearaway.ini`. Existing profiles can keep their previous settings file.

To build the DLSS bridge for development, run `.\tools\build-dlss.ps1 -SdkRoot <NVIDIA-SDK-folder>` with Visual Studio 2022 Build Tools and the Vulkan SDK. The script stages the bridge, the NVIDIA runtime from your SDK, and its license next to the development executable. [Windows packaging](docs/release.md#windows-package)

## Credits

- Original PC runtime by [saulob](https://github.com/saulob).
- The Vulkan renderer derives from [shadPS4](https://github.com/shadps4-emu/shadPS4).
- [The Last Guardian Definitive](https://github.com/tabnul/the-last-guardian-definitive/blob/master/port/docs/upscaling.md) provided a reference for temporal upscaling.

See the [license](LICENSE) and [third-party notices](packaging/licenses/THIRD-PARTY-LICENSES.txt).
