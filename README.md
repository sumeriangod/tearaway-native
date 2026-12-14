# Tearaway Native

A native PC port of Tearaway Unfolded for PlayStation 4 (PS4), targeting Windows.

<p align="center"><a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a></p>

The original PS4 x86-64 game runs through replacement system libraries and a Vulkan renderer derived from shadPS4. Bring the game files from your own copy of Tearaway Unfolded.

## What's new in v0.2.4

- The Squirrel King's first photo can now finish even if the game supplies an invalid focus distance. In that case the camera takes a sharp picture without depth of field.
- Press **D-pad Up** to level a gyro controller, including roll. See [Controls](#controls) for the crown and camera.
- Fixed flickering shadows and lighting on the approach to the pier in the Monoliths.
- On EU and USA 1.04, startup prepares 680 shader variants and 1,243 pipelines gathered across 18 chapters. The 1.00 catalog now includes 289 variants and 395 pipelines, including effects from the camera. Allow extra time for the first launch after updating.

[Windows v0.2.4 release notes](docs/releases/v0.2.4.md) · [Windows v0.2.3 release notes](docs/releases/v0.2.3.md) · [Windows v0.2.2 release notes](docs/releases/v0.2.2.md) · [Windows v0.2.1 release notes](docs/releases/v0.2.1.md) · [Windows v0.2.0 release notes](docs/releases/v0.2.0.md)

## Play it

You need Windows 10 version 1903 or later, an x64 CPU with AVX and LZCNT, and a Vulkan 1.3 graphics driver.

1. Extract the Windows ZIP from the [latest release](https://github.com/sumeriangod/tearaway-native/releases/latest) and open `tearaway.exe`.
2. Choose **Play → Install game…** and select a supported copy.
3. When the launcher shows **Ready to play**, select **Play**.

| PS4 copy | Supported input |
| --- | --- |
| Europe 1.04 (CUSA00562) | Complete PKG or complete extracted game folder |
| Europe 1.00 (CUSA00562, experimental) | Base game PKG or complete extracted game folder |
| USA 1.04 (CUSA01607) | Complete extracted game folder |
| USA 1.00 (CUSA01607, experimental) | Base game PKG or complete extracted game folder |

An extracted folder must contain `eboot.bin`, `sce_module`, and `sce_sys`. With multiple versions installed, select the active one on the **Play** page. New profiles start at 1080p in 16:9 with the original 60 FPS gameplay target. [Supported copies](docs/GAME_BUILDS.md)

The ZIP includes `recomplauncher.json`. RecompLauncher accepts the same inputs and keeps setup files, settings, and saves in its assigned data folder. [RecompLauncher integration](docs/release.md#recomplauncher)

## Controls

Press **F1** or **L3 + R3** to open the PC options in game. Choose **Gameplay → Exit to Desktop** to quit. **F11** toggles fullscreen.

| Action | Control |
| --- | --- |
| Aim the Guiding Light | Hold the **right mouse button** and move the mouse whenever the game enables the light. On a pad, hold a trigger and aim with motion controls or the right stick. |
| Level the camera on a gyro controller | Hold the pad level and tap **D-pad Up** to reset aim and roll. Do this before opening the lens menu, where Up also selects a lens. |
| Press the touchpad on Xbox | Press **Back** on Xbox 360 or **View** on newer pads. |
| Swipe on Xbox | Hold **Back/View** and flick the **right stick** in the requested direction. Flick up for wind. Return the stick to center to repeat. |
| Draw on the touchpad with a mouse | Hold the **left mouse button** and drag. Release to lift your finger, or click briefly to tap. |
| Draw on the touchpad with an Xbox pad | Hold down the **left stick** (L3), then hold **Back/View** and move the **right stick**. Release **Back/View** to lift your finger. Keep L3 held to reposition. |
| Swipe on PlayStation | Use the touch surface directly on a DualShock 4 or DualSense that SDL recognizes. |

To send just a swipe on Xbox, tilt the right stick before pressing **Back/View**. During messenger selection with a mouse, drag the stamp to the envelope and release the right button to place it.

For the Squirrel King's crown, draw a closed outline and lift your finger. Select another colour with **R2/RT** and draw the jewel. Hold **R2/RT** to move the jewel onto the crown, then move the crown into the envelope. Press **R2/RT** to glue it onto the squirrel and **Circle/B** to finish.

Under **Controls → Controller prompts**, choose **Auto**, **Xbox**, or **PlayStation**. The setting applies on the next launch. **Auto** follows the controller assigned to player one, including during play. If Steam Input presents your PlayStation pad as Xbox, choose **PlayStation** to see the original symbols.

Open **Controls** in the launcher or press **F1 → Controls** while playing to adjust **Gyro sensitivity** and **Virtual touchpad sensitivity**. Both range from 50% to 200% in 25% steps and default to 100%. The gyro setting scales a controller's motion sensor. The touchpad setting scales left-button drags from the first mouse contact and right-stick drawing. Taps, physical touchpads, preset swipes and right-button Guiding Light aiming keep their usual behavior.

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

- EU and USA 1.04 use the `CUSA00562` and `CUSA01607` save folders. The base versions use `CUSA00562-1.00` and `CUSA01607-1.00`. **About → Save backups** can back up or restore `savedata` while the game is closed. Restoring first backs up the current saves.
- Choose the language under **Gameplay → Game language**. The USA release keeps its own language setting and offers US English, Canadian French, Latin American Spanish, and Brazilian Portuguese.
- The **DLC** page imports costume packs from extracted folders or individual PKGs. **The Pop-Up Pack** and **The Torn-Away Pack** work with 1.00 and 1.04. **Tearaways for the Holidays** requires 1.04, which includes its costume assets. Add-ons load on the next game launch. [Importing add-ons](docs/DLC.md)
- **Trophies** shows the 35 trophies shared by both releases. The catalog follows the game language in Italian or English, with English as the fallback. Unlocks are shown in-game and recorded locally. A trophy key is optional and lets the launcher read the original text from the game's package.

### Continue a 1.00 save in 1.04

Use the 1.04 build of the same region. The launcher uses separate save folders for 1.00 and 1.04, so copy the save when switching versions.

| Region | 1.00 folder to copy | Name for the 1.04 copy |
| --- | --- | --- |
| Europe | `CUSA00562-1.00` | `CUSA00562` |
| USA | `CUSA01607-1.00` | `CUSA01607` |

1. Close the game. In your Tearaway Native data folder, copy `user/savedata` to a backup location. If you use RecompLauncher, start from the data folder it assigns to Tearaway Native.
2. Open the original `user/savedata/1` folder.
3. If the 1.04 folder already exists, move it to a backup location first. Copy the contents of the 1.00 folder, including all subfolders, directly into an empty folder with the matching 1.04 name above.
4. Start the matching 1.04 build and check that your checkpoint resumes. When both builds are installed in the Tearaway Native launcher, select 1.04 on **Play**.

Checkpoint resume was verified in both regions. Early tutorial autosaves can still resume at messenger selection in either version.

## Troubleshooting

- If setup cannot identify your copy, check the region and version against the table above and select the complete PKG or extracted folder.
- If startup reports that Vulkan 1.3 is unavailable, check your graphics driver and the card selected under **Display → Graphics card**.
- **About → Export diagnostics** saves a local text report with session details and filtered personal data.
- For a repeatable freeze, turn on **About → Detailed logging** and **Trace PS4 calls**, then start the game. The session log lists active PS4 runtime functions and call counts every two seconds, with `new` marking first use. The trace omits arguments. It defaults to off and can affect performance. Turn it off after reproducing the issue.
- If an animation or movement looks too fast or too slow, keep **About → Detailed logging** on. Press **F3** when you see it, then press it again to stop Visual Diagnostics. After quitting the game, choose **About → Export diagnostics** and attach `TearawayNative-diagnostics.txt` to your report with the chapter and what was moving. The report keeps the four most recent marks, their preceding timing samples and the last two minutes of samples.

## How it works

The launcher prepares a boot image from the installed game files. On the first run and whenever the shader catalog changes, the renderer prepares missing catalog entries for the active GPU from your installed copy's shaders. The EU and USA 1.04 catalog includes effects from all 18 chapters, the theatre, the crown editor and the camera. On 1.00 it covers the opening scenes and effects used in the Monoliths. The renderer reuses compatible cache entries and compiles other variants as you play. [Paper scraps and flowers](docs/FOGLIETTI_E_FIORI.md)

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
- [dark-knight75's Tearaway Unfolded PC](https://github.com/dark-knight75/tearaway-unfolded-pc) provided the reference for shader resource table recovery, input sensitivity controls and PS4 call tracing.

See the [license](LICENSE) and [third-party notices](packaging/licenses/THIRD-PARTY-LICENSES.txt).
