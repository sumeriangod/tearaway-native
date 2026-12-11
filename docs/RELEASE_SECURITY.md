# Release security checks

Check the final Windows artifacts after packaging. Repackaging can change the ZIP hash and rebuilding can change the
executable hashes, so any scan report should identify the exact file published.

Scan the ZIP, the executable and the bundled DLLs individually. Uploads stay manual.

| File | Why |
| --- | --- |
| `TearawayNative-v<version>-windows-x64.zip` | What Windows players download |
| `tearaway.exe`, from `dist\TearawayNative-v<version>-windows-x64\` | The program Windows players run |
| `tearaway_dlss.dll`, from the same folder | The bridge loaded for experimental DLSS modes |

`tools\package.ps1` prints the ZIP and `tearaway.exe` hashes when it finishes. Check each VirusTotal report against the
SHA-256 of the corresponding file in the release.

## How the executable is built

- Compiled with `-O2 -g -DNDEBUG`, the level the tests and the manual play run at. `CMakeLists.txt` sets it for
  Release, the gates refuse any other level, and the debug paths are fixed (`-fdebug-prefix-map`), so any checkout and
  build folder gives the same programs and the same symbols.
- `tearaway.exe` is linked with ThinLTO (`-flto=thin`, the LTO backend at `--lto-O2`, the same level as the compile) across the program
  and the project libraries it links, in the Windows Release configuration only. The development build and every
  test binary stay non-LTO.
- Linked with `--no-insert-timestamp`: the PE header carries no link time, so the same inputs link to the same bytes.
- The packaged `tearaway.exe` is staged with `llvm-objcopy --strip-all`.
  The debug information (DWARF and symbols) stays in `dist\TearawayNative-v<version>-windows-x64-symbols\`, outside the
  ZIP, for crash dump analysis. `tearaway.exe` has no debug link because its section name would need a COFF string table after the
  last section. It keeps only the build id the linker writes (the `.buildid` section and its CodeView debug directory),
  with no debug section, no COFF string table and no data after its last section. `tools\package.ps1` refuses a staged
  program that still has a time stamp or symbols, and an `tearaway.exe` with a debug link, a debug section or
  trailing data; `tools\check-release-folder.ps1` checks it again in the ZIP.
- The build enables ASLR (`DYNAMIC_BASE`) and DEP (`NX_COMPAT`). The loader keeps high-entropy ASLR off to reserve
  the address range the PS4 game uses.
- Every Windows compile command uses `-fstack-protector-strong`; the Release gate refuses a build without it. The
  release check refuses a program without ASLR or DEP, with a console subsystem, with a section both writable and
  executable, or a `tearaway.exe` whose manifest does not declare `asInvoker`.
- At run time no host code is writable and executable at once: the shader resource table walkers the GPU code
  generates are written through a read-write view and run from a read-execute view of the same pages.
  `tearaway.exe` takes the current directory out of the DLL search path.
- Guest memory keeps the protections the PS4 game asks for, writable and executable together only when it asks.
  Its views are mapped with that maximum so a later protection change of the game can still be honoured.

## Release report

Record the SHA-256 for each artifact and the report URL for each scan performed.

| File | SHA-256 | VirusTotal URL |
| --- | --- | --- |
| Windows ZIP | | |
| `tearaway.exe` | | |
| `tearaway_dlss.dll` | | |

## Before publishing

Do not publish while an engine flags any of these files, unless the detection has been investigated to a conclusion
and that conclusion is written down. A detection of a program that was not changed can be sent to the vendor as a
false positive (Microsoft: https://www.microsoft.com/wdsi/filesubmission), with the file's SHA-256.

Never work around a detection by packing, obfuscating or encrypting the program, by disabling a security product or
by asking players to add an exclusion.
