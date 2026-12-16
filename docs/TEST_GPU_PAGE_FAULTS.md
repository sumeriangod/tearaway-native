# GPU page fault collector regression test

The renderer's page fault readback contains 1,024 64-bit words. Word zero is the request counter, so each pass can return up to 1,023 page addresses. The collector retains excess bits for another pass and the CPU caps its reads at that capacity. The bitmap is cleared before the first guest shader, and non-coherent readback memory is flushed and invalidated around GPU access.

The opt-in Vulkan test runs the production collector shader on the local GPU. It checks empty input, 1, 63, 1,023, 1,024, 1,800 and 2,048 requests. Each returned address must be aligned, requested and unique. Pending bits must account for every address still to be returned. Padding after the output must remain intact.

Build and run it from an existing CMake build with Vulkan available.

```powershell
cmake --build build/cmake/clang64-release --target tearaway-fault-buffer-tests
./build/cmake/clang64-release/bin/tearaway-fault-buffer-tests.exe
```

The executable also accepts a SPIR-V path to compare an earlier collector. The earlier shader fails the 1,024-request case because it clears the bitmap while returning only 1,023 addresses. The test itself caps reads to the valid output capacity.

On 2026-12-16, the corrected shader passed all cases on an NVIDIA GeForce RTX 3080 Ti. The earlier shader reproduced that dropped-request failure. A separate 57-minute gameplay run completed without device loss on the same GPU. The exact trigger of the earlier orchard crash remains unconfirmed.
