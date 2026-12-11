# Linux and Steam Deck

The supported release and gameplay tests of Tearaway Native target Windows x64. Linux and Steam Deck testing is deferred.

The source tree contains Linux build tooling for contributors. `tools/build.sh` builds the port and `tools/package-linux.sh` stages an AppImage. The release tooling expects the Ubuntu 20.04 environment prepared by `packaging/linux/ci-deps.sh`. On Windows, the Linux packaging path uses WSL2. Its output needs its own build and gameplay validation.

For the supported package and build requirements, see [Play it](../README.md#play-it) and [Windows packaging](release.md#windows-package).
