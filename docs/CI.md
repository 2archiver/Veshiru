<!--
SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Veshiru CI and release guide

Veshiru is a Windows-exclusive emulator. GitHub Actions builds, tests and publishes 64-bit Windows
packages only; Linux and macOS artifacts are not produced.

## Live workflows

| Workflow | File | Triggers | Purpose |
| --- | --- | --- | --- |
| `build-check` | `.github/workflows/build-check.yml` | Pull requests & pushes to `main`, manual dispatch | Compiles `veshiru`, `veshiru-cmd` and `tests` with LLVM 22 `clang-cl` (`-DENABLE_WERROR=ON`) and runs the CTest suite (skipped automatically for docs-only PRs). The scripts in `tools/nx2` are not run by any workflow. |
| `release-binaries` | `.github/workflows/release-binaries.yml` | Manual dispatch; publishing from `main` only | Builds ThinLTO (`windows-x86_64`) and ThinLTO + PGO (`windows-x86_64-pgo`) archives, checks both console executables and their version, and uploads verified archives with `SHA256SUMS.txt`. Publishes only when explicitly selected. |

Every job declares an explicit `timeout-minutes` budget and least-privilege `permissions:` (`contents: read` on build/test jobs; `contents: write` only on tag/release jobs), and checks out repository code with `persist-credentials: false`.

## Supply-chain and checksum verification

All external toolchain and dependency downloads in CI are cryptographically verified before use:

- **LLVM 22.1.8 (`clang-cl` / `lld-link` / `llvm-lib` / `llvm-profdata`)**: pinned SHA-256 verified in `tools/windows/install-llvm.ps1`.
- **Vulkan SDK 1.4.341.1**: SHA-256 verified against LunarG's official digest endpoint (or `$env:VULKAN_SDK_SHA256`) plus Windows Authenticode signature verification (`Get-AuthenticodeSignature`) in `tools/windows/install-vulkan-sdk.ps1`.
- **Compiler caches (`ccache` 4.14.2 / `sccache` 0.19.0)**: pinned SHA-256 verified before archive extraction in `build-check.yml` and `release-binaries.yml`.
- **CPM source & binary packages (`cpmfile.json`)**: verified against pinned SHA-512 / SHA-256 digests in `CMakeModules/CPMUtil.cmake`, including cached `.cache/cpm` hash marker validation (`needs_refetch`).
- **RenHDrum v0.5.0 (`renhdrum.dll`, third-party prebuilt binary bundled for HD rumble)**: pinned SHA-256 verified in `release-binaries.yml` before the build; the hash is in the workflow, not read from RenHDrum's own `SHA256SUMS.txt`. The same job checks that the file is an x86-64 PE exporting every function Veshiru resolves, and that the packaged copy is the checked file. `build-check` neither downloads nor needs it.
- **GitHub Actions**: every `uses:` in the three workflows names a full commit SHA, with the tag it was taken from in a comment.
- **Release archives & in-app updater**: `release-binaries.yml` generates `SHA256SUMS.txt` over `veshiru-windows-x86_64.zip` and `veshiru-windows-x86_64-pgo.zip`. The in-app updater (`UpdateDialog`) requires a matching entry in `SHA256SUMS.txt` (or GitHub's asset `sha256:` digest) and verifies the downloaded `.zip` before invoking `veshiru-updater.exe`.

## Version, tags and updater rules

`VERSION` at the repository root is the single source of truth for the semantic version and must contain one stable `X.Y.Z` line for a release.

- **No automatic releases** are published on pushes or on a schedule. Build checks continue to run on pull requests and pushes to `main`.
- **Package validation**: dispatch `release-binaries` from the candidate branch with `release_tag` set to `vX.Y.Z` matching `VERSION` and leave `publish_release` off. The Actions artifact `veshiru-package-vX.Y.Z-<commit>` includes the two updater-compatible archive names and `SHA256SUMS.txt`. No tag or release is created.
- **Stable tagged releases**: dispatch the same workflow from `main` with `publish_release` on only after validation and approval. Both the tag and `-DVESHIRU_BUILD_TAG` receive `vX.Y.Z`, `GenerateSCMRev.cmake` marks `IS_DEV_BUILD` as `false` (even on local tagged checkouts where `VESHIRU_BUILD_TAG` is omitted), and the release body is extracted from `## [X.Y.Z]` in `CHANGELOG.md`.
- **Update eligibility (`UpdateChecker::SelectUpdate`)**:
  - Installed `vX.Y.Z` stable builds are offered newer `vX.Y.Z` stable releases.
  - Installed `build-N` pre-release builds are offered newer `build-M` pre-releases (`M > N`) **and** newer `vX.Y.Z` stable releases so preview users transition onto stable releases automatically.
  - Release candidates (`-rcN`) are never auto-offered by the background update checker.

## Windows PGO profile (`veshiru-windows.profdata`)

`windows-x86_64-pgo` compiles `veshiru.exe` and `veshiru-cmd.exe` (`veshiru-updater.exe` explicitly strips PGO flags to stay lightweight and self-contained) with `-flto=thin -fprofile-use=veshiru-windows.profdata`.

The profile build configures with `-DVESHIRU_PGO_BUILD=ON`, so it names itself `veshiru-pgo` in the window title and the About dialog, and its startup log line ends with `| PGO`. The plain build keeps the `Veshiru` name. `VESHIRU_PGO_BUILD=AUTO` (the default) also detects a `*-pgo` `VESHIRU_BUILD_PLATFORM`, `VESHIRU_PGO_USE`, or `-fprofile-use` in the compiler flags, so a local profile build is named the same way.

`veshiru-windows.profdata` is an LLVM v13 indexed IR profile (`clang-cl` MSVC ABI, `?`-mangled C++ symbols and `D:\a\Veshiru\Veshiru\` normalized internal-linkage paths) merged with balanced session weights across Switch 1 and Switch 2 gameplay workloads (81,877 functions, Lichii's Windows profile among them at a third of the weight, covering `Core`, `Vulkan`, `VideoCommon`, `Shader`, `Dynarmic`, `AudioCore`, NUP zstd streaming and Qt UI paths).

### Building with the profile locally

`VESHIRU_PGO_USE` applies the profile with the same flags the release workflow passes through `CMAKE_C_FLAGS`/`CMAKE_CXX_FLAGS` (`-fprofile-use=<profile>`, `-Wno-error=profile-instr-out-of-date`, `-Wno-error=profile-instr-unprofiled`, and `-Wno-error=backend-plugin` under `clang-cl`), so a local profile build is optimized the way the published one is:

```powershell
cmake -S . -B C:/lx/build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  "-DVESHIRU_PGO_USE=$PWD/veshiru-windows.profdata" `
  "-DCMAKE_C_COMPILER=$env:LLVM_ROOT/bin/clang-cl.exe" `
  "-DCMAKE_CXX_COMPILER=$env:LLVM_ROOT/bin/clang-cl.exe" `
  "-DCMAKE_LINKER=$env:LLVM_ROOT/bin/lld-link.exe" `
  "-DCMAKE_AR=$env:LLVM_ROOT/bin/llvm-lib.exe"
```

A missing profile is a configure error, a non-Clang compiler warns and builds without one, and `VESHIRU_PGO_USE` with `VESHIRU_PGO_GENERATE` is refused: a build either records a profile or is optimized with one. `veshiru-updater.exe` keeps its `-fno-profile-instr-use -fno-profile-instr-generate` override.

### What the release workflow checks

Before it configures, the `windows-x86_64-pgo` job reads the profile's summary with `llvm-profdata show` from the pinned LLVM (after stripping any 8-byte inter-bucket alignment padding into a temporary copy, since `clang-cl -fprofile-use` looks up buckets by offset while `llvm-profdata show`'s sequential payload iterator requires contiguous buckets) and writes its SHA-256, the tool's exit code and the counts to the job summary and to a check annotation. It fails when `llvm-profdata` cannot read the profile, or reports no functions or a maximum function count of zero; it warns under `50,000` functions (the committed profile has 81,877). A profile that is unreadable or empty therefore fails the build instead of shipping a package that is PGO in name only.

The check reads the summary only. The per-function listing (`--all-functions --counts`, tens of megabytes for this profile) crashed the first version of the step on the runner with exit code 139, so the per-function audit (MSVC-mangled symbols, functions with a non-zero count) is done by `tools/windows/merge-pgo-profiles.ps1` where a profile is produced.

### Performance recordings from the app

Every release carries `veshiru-recorder.exe`: the same source built with `VESHIRU_PROFILE_RECORDER=ON` (`-fprofile-generate`, counting in bursts of about one in fifty with LLVM's sampled instrumentation, no ThinLTO: the functions' hashes are the same without it). `veshiru.exe` has no counters. **Settings > Testing > Performance Recording** closes Veshiru, runs the recorder on the same games, keys, saves and settings, and puts `veshiru-recording-<date>.zip` on the desktop when it ends, also after a crash (`src/veshiru/testing/profile_recording.h`). The zip holds `recording.json` (commit, version, compiler, and the title, ID and seconds of each game) and the raw counters.

1. Add the zips to the profile, any number at once:
   ```bash
   python3 tools/pgo/add_recordings.py veshiru-recording-*.zip
   ```
   It says which games and which commit each one is from, how many source files changed since, gives every recording the same weight, and writes `veshiru-windows.profdata`.
2. Commit the profile and push the commit to a branch named `claude/pgo-compare-<topic>`, or dispatch `pgo-compare`. It builds the test program with the old and the new profile and times both on one machine. That covers code that runs without a game, not a game's frame rate.
3. Release as usual. The release workflow has the recorder write a recording and reads it back, and reports the recorder's and the packages' sizes as annotations.

File-local functions are stored under their source path, and functions in an anonymous namespace also under a hash of it. The profile must name the checkout the release is built in, `D:\a\Veshiru\Veshiru\`; `tools/pgo/add_recordings.py --names-only` corrects one that does not.

### Retraining a multi-game PGO profile

Use the same LLVM major/minor version installed by `tools/windows/install-llvm.ps1` (LLVM 22.1.8). `tools/windows/pgo-train.ps1` runs the steps below in one go (`pwsh ./tools/windows/pgo-train.ps1 -Session MarioKartWorld,OcarinaOfTime,Library`); the manual steps are:

1. Configure an instrumented Release build using the built-in `VESHIRU_PGO_GENERATE` CMake option:
   ```powershell
   cmake -S . -B build/pgo-instr -G Ninja `
     -DCMAKE_BUILD_TYPE=Release `
     -DVESHIRU_PGO_GENERATE="$PWD/build/pgo-raw" `
     "-DCMAKE_C_COMPILER=$env:LLVM_ROOT/bin/clang-cl.exe" `
     "-DCMAKE_CXX_COMPILER=$env:LLVM_ROOT/bin/clang-cl.exe" `
     "-DCMAKE_LINKER=$env:LLVM_ROOT/bin/lld-link.exe" `
     "-DCMAKE_AR=$env:LLVM_ROOT/bin/llvm-lib.exe"
   cmake --build build/pgo-instr --target veshiru --parallel
   ```
2. Record one subdirectory per representative game workload so no single long session dominates:
   ```powershell
   $env:LLVM_PROFILE_FILE = "$PWD/build/pgo-raw/game1/veshiru-%m-%p.profraw"
   .\build\pgo-instr\bin\veshiru.exe
   ```
   Repeat for 3–5 representative Switch 1 and Switch 2 titles (`game2`, `game3`, …) and exit `veshiru.exe` cleanly after each run so atomic counters flush on exit.
3. Merge and weight-balance all sessions into `veshiru-windows.profdata`:
   ```powershell
   pwsh ./tools/windows/merge-pgo-profiles.ps1 -ProfileRoot build/pgo-raw -Output veshiru-windows.profdata
   ```
   The merge prints the result's SHA-256 and warns when a subsystem has no symbols or when the result is under the release floors (`-MinTotalFunctions`, `-MinHotFunctions`); `-StrictCoverage` turns both into errors.
4. Commit the updated `veshiru-windows.profdata` at the repository root.
