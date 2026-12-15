# First launch on Windows

1. Extract the Windows ZIP into a writable folder and open `tearaway.exe`.
2. Select **Play → Install game…** and choose one of the [supported copies](GAME_BUILDS.md).
3. Select **Play** when the launcher reports **Ready to play**.

The launcher verifies the files and prepares a boot image. On first play with an empty shader cache, the renderer prepares known shader variants and Vulkan pipelines for the active graphics card. Later launches reuse that cache. The renderer compiles other variants as you encounter them in play.

When upgrading from v0.2.6 or earlier, AMD and other GPUs that handle clipping natively rebuild their shader and pipeline cache once. Let preparation finish before playing. The standard NVIDIA driver path keeps its compatible cache. You can leave your cache and saves in place.

On an HDD, Tearaway loads the cached pipelines before gameplay so disk reads do not compete with loading your save or the first level. This can take longer at startup. Windows identifies the drive that holds the cache, even if the game is on a different drive. On SSDs and drives of unknown type, a complete cache still loads in the background.

The preparation screen can also return if a run was interrupted, required files are missing or a driver update invalidated the pipeline binaries. Tearaway keeps the available entries and prepares the missing ones. If the HDD warm-up makes no progress for five minutes, the remaining work can continue in the background. On other drives, recovery uses a five-minute limit.

New profiles start at **1080p** and **60 FPS**. Choose the render resolution on the **Graphics** page and the gameplay frame rate on the **Gameplay** page. Apply changes and restart to use a new render resolution or gameplay frame rate.

For an existing profile, reuse its data folder to continue your save. The European and USA saves are kept separately. **About → Save backups** can back up or restore saves while the game is closed.

See the [README](../README.md#troubleshooting) for the controls and how to export diagnostics.

## CPU scheduling on Windows

By default, Tearaway asks Windows to favor performance for three rendering threads. This can help when a hybrid CPU runs those threads on its efficiency cores. Windows still chooses the cores. Power use may increase, particularly on a laptop.

To disable the request for one launch, run this from the folder containing `tearaway.exe` in Command Prompt.

```bat
cmd /c "set TEARAWAY_RENDER_QOS=0&& tearaway.exe"
```

When enabled, the session log records the result for each thread under `Render scheduling:`. If Windows declines a request, gameplay continues with normal scheduling.
