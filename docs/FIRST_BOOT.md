# First launch on Windows

1. Extract the Windows ZIP into a writable folder and open `tearaway.exe`.
2. Select **Play → Install game…** and choose one of the [supported copies](GAME_BUILDS.md).
3. Select **Play** when the launcher reports **Ready to play**.

The launcher verifies the files and prepares a boot image. On first play with an empty shader cache, the renderer prepares known shader variants and Vulkan pipelines for the active graphics card. Later launches reuse that cache. The renderer compiles other variants as you encounter them in play.

New profiles start at **1080p** and **60 FPS**. Choose the render resolution on the **Graphics** page and the gameplay frame rate on the **Gameplay** page. Apply changes and restart to use a new render resolution or gameplay frame rate.

For an existing profile, reuse its data folder to continue your save. The European and USA saves are kept separately. **About → Save backups** can back up or restore saves while the game is closed.

See the [README](../README.md#troubleshooting) for the controls and how to export diagnostics.
