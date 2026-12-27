# Changelog

All notable changes to Veshiru are documented here, in engineering voice: what changed, why, and what
has been verified. Each release's page shows the short, user-facing notes in
`docs/release-notes/<X.Y.Z>.md` when that file exists, and this file's `## [X.Y.Z]` section
otherwise (release candidates use the section of the version they are a candidate for). New entries
go under `## [Unreleased]`; `tools/ci/bump-version.sh` turns them into a version section.

## [Unreleased]

## [4.4.0] - 2026-12-27

### Performance

- **Lichii's CPU, memory and sound work merged, and its GPU work up to today** (zortos293/Lichii
  `41a81a5edb`, GPL-3.0). 4.3.0 took the GPU half of build 650 only; the CPU recompiler, guest memory
  and audio changes since mid November had not reached Veshiru. New here: one JIT code cache shared
  by all guest cores with a lock-free lookup, the November and December x64 code generation work
  (dense hot code, host return prediction, host flags kept between instructions), the guest counter
  read inline, coalesced GPU mapping runs, software read traps and the page watch, asynchronous
  shader translation with a reused stage cache, and fast-linked pipelines on the emulated path.
- **NVIDIA: shaders read an access's only possible buffer directly** (Lichii #4140, #4143, merged
  upstream today). Lichii measured half the build time for Ocarina of Time's vertex and fragment
  pipelines (220 s to 106 s) and a longest cold-cache freeze of 3 s instead of 14 to 15 s, on an L4.
- **The GPU front thread sleeps through packets it does not wait for** (Lichii #4118).
- **CPU code a game needed before is compiled ahead by idle cores.** The blocks each build of a game
  had compiled are listed in `cache/jit_blocks`; at the next launch guest cores with nothing to run
  compile them into the shared cache. After Eglantine's `8ffeb17af0`, which has a cache per core.
  `EDEN_NX2_JIT_AHEAD=0` turns it off.
- **ASTC textures decoded on the CPU are 4 to 7 times faster**: Lichii's SSE4.1 decoder with
  Veshiru's own scalar path under it. 1024x1024 textures: 4x4 blocks 20.7 to 2.9 ms, 6x6 11.0 to
  2.3 ms, 8x8 7.6 to 1.7 ms on one test machine. All 14 block sizes give the same pixels as 4.3.0.
- **Force maximum clocks steps aside for the game.** Its filler work ran back to back on the graphics
  card, also while a game had the card fully busy. It now follows how long a filler takes: half of an
  idle card's time, long pauses on a busy one.
- **The guest counter stays inline with Sync Core Speed on** at 100% speed, where the sync changes
  nothing. Every read of it left the JIT before.

### Added

- **Settings > Testing > Performance Recording.** Start closes Veshiru and opens the recorder
  (`veshiru-recorder.exe`, the same program with counters); after a session, one zip on the desktop
  holds the counts, the version, and which game ran for how long. It is also written after a crash,
  up to the last full minute. `veshiru.exe` carries no counters. `tools/pgo/add_recordings.py` puts
  recordings into the PGO profile in one step, and the `pgo-compare` workflow times two profiles on
  one machine. See `docs/CI.md`.
- CPU settings **Compile CPU code at startup** and **Back off spinning threads**, and **Mario Kart
  World: 60 FPS mode**, all from Lichii and off by default.

### Changed

- **Force maximum clocks starts off**, as in Lichii and Satsuma. It heats a laptop whose processor
  and graphics card share their cooling. A choice already stored is kept.
- **Home screen: square icons with the name underneath.** Every game in the row, the selected one
  included, is its own square icon, uncropped, with its name below it. The wide card of 4.3.0 is
  gone: the selected icon is a little larger and keeps the turning outline, and its play time,
  compatibility, Play, Options and Favorite sit under its name.
- **HOME Menu closer to the Switch 2.** Sizes and spacing now follow a screen capture of the
  console: the selected game's name is centered over its tile, the ring has a clear gap around the
  game, and the tiles, dock, labels, clock and button hints have the console's sizes. The battery
  shows this PC's own charge, the controller at the bottom left is the kind player 1 uses, and the
  last game played comes first. Down goes to the closest dock button, and the ring knocks at the end
  of a row, with a sound of its own. The icons and sounds are still drawn and synthesized in
  Veshiru, and the buttons do what they did before.

### Removed

- **The OpenGL renderer**, as upstream. Vulkan was the default already; a stored OpenGL choice becomes
  Vulkan. The game list's "Remove OpenGL Pipeline Cache" went with it.
- **Settings > Performance > GPU.** Two of its four switches repeated what is on by default
  (`EDEN_NX2_SPLIT=2`, `EDEN_NX2_FENCE_BATCH=1`), and nothing read the other two
  (`EDEN_NX2_HOST_IMPORT`, `EDEN_NX2_BANK_REUPLOAD`). `nx2_switches.txt` works as before.
- Thirteen stored settings that nothing read any more.

### Fixed

- Settings > CPU no longer stretches its rows over the whole page.
- Ocarina of Time, Mario Kart World, Tears of the Kingdom, Yoshi and Donkey Kong Bananza fixes from
  the same Lichii range, and a CPU recompiler error with two constants that cancel out (Lichii #4130).

### Verified

- All 14 test programs pass on Windows (clang-cl) and on Linux. Tests that need a graphics card were skipped.
- The PGO profile is 4.3.0's. A repaired one, with Lichii's Windows profile added, timed level with it
  (+0.1% over 488 tests on one Windows machine), so it stayed out.
- A build for x86-64-v3 (AVX2) showed no clear gain over 337 tests, so releases stay on the older
  instruction set and keep running on processors without it.
- Checked without a game; nobody has compared frame rates with Lichii or Eglantine for this version.

## [4.3.0] - 2026-12-27

### Changed

- **Lichii build 650 merged.** 4.2.0 carried selected fixes from Lichii (zortos293/Lichii, GPL-3.0);
  this merges its GPU, shader, texture and buffer cache, input and audio work up to build 650 (fork
  point 87d84d513). Veshiru keeps its own settings, frame generation, VRAM policy, stage cache, safe
  image outputs and performance summary.
- **New app icon** in every executable.
- **GPU render thread on by default (Lichii #3219).** Vulkan commands are recorded on GPURender (the
  render follower), which the build 650 merge brought in. Apply Recommended Settings sets it, and an
  existing config is moved to on once (`render_thread_default_migrated`). The pinning plan gives
  GPURender a physical core of its own on CPUs with 8 or more performance cores; with fewer (the
  i7-10750H has 6) it runs on the guest cores' processors instead of wherever the scheduler puts it.
  Drivers the follower does not support (AMD proprietary, MoltenVK, no host query reset) keep it off
  as before; Graphics > Extras > GPU render thread or `EDEN_NX2_RENDER_FOLLOWER=0` turns it off.
- **Redesigned interface.** The library opens on a new home screen (`HomeView`, replacing the 4.2
  carousel): one row of covers, last played first, in which the selected game opens into a wide
  card with its play time, file details and Play, Options and Favorite. The backdrop takes its
  color from the selected cover, a blue outline turns around the card, and a row of tiles below
  changes console mode, GPU accuracy, window filter, anti-aliasing, frame generation and volume.
  All of it works by mouse, keyboard and controller; the hints show the names of the connected
  controller's own buttons. The idea of a dark home screen built around a row of large covers with
  a turning outline comes from FilDev's Satsuma; the layout, the opening card and the drawing code
  are Veshiru's. Only the outline is redrawn while nothing moves, and nothing is while the window is
  inactive or a game runs.
- **One header in place of the menu bar and the filter bar** (View > Simple Interface, on by
  default): Home, Library and List, Search, Open Game, Add Folder, Settings and More, which opens the
  menu bar's own menus. While a game runs it shows Pause/Resume and Stop. The full status bar and
  its renderer, GPU accuracy, filter, anti-aliasing, effects, refresh and multiplayer chips return
  with the classic layout.
- **Theme.** `style.qss`, the palette, the cover grid, the loading screen, the empty library and
  the dialogs share one deeper blue with raised cards, pill tabs and navigation. Settings shows the
  open page's name and a line about it above its tabs.
- **Testing page in Settings.** Debug moved from General to a page of its own at the end of the
  list.
- **HOME Menu applet.** The colored ring the settings row already had now turns around the
  selected game as well, in the same colors; the game icon keeps its size and place. It is timed by
  the clock, so its speed no longer depends on the frame rate.
- The first start after this update (What's New version 4) turns on Veshiru Blue, the simple
  interface and the home screen once. Games, folders, saves and every other setting stay.

### Fixed

- The HOME Menu's 12-hour clock showed 24-hour times next to AM and PM.

Ported from Lichii (zortos293/Lichii, GPL-3.0) after build 650; each commit cites its source.

- GPURender no longer waits for read downloads it plays later (#3330).
- The audio renderer queue is sized to the host callback's demand (#3213).
- Dynamic vertex input is recorded again when a stride changes, also with extended dynamic state
  (#3527).
- The Ampere I2F and F2F conversion widths are decoded (#3376).
- NVMap releases a handle's device share with its last owner (#3476).

Not ported: Lichii #3595 (MemoryManager run coalescing, GPU depth-stencil DMA downloads, Mario Kart
World map staging) touches Veshiru's own memory manager and present pacer in 23 places and needs a
port of its own; #3239 changes `RescheduleEvent`, which Veshiru does not have; #1704 (Mario Kart
World 60 FPS mode) is covered by Veshiru's dynamic frame-rate mode, on by default.

### Verified

The Windows clang-cl build and its 14 test programs pass. The interface was run on Windows from a 4.2
config, with placeholder games: home, library, list, every settings page, game properties and the
HOME Menu. No game has been run with this version, and the interface has not been checked while a
game runs, with a physical controller or on the GTX 1650 laptop.

## [4.2.0] - 2026-12-11

### Added

- **Performance Profile (Graphics > Performance Profile).** `common/hardware_profile.h` classifies
  the host from its physical cores, system RAM and the selected Vulkan device's memory (integrated
  GPUs count as low) and the weakest part picks Light, Balanced or Quality; Auto, the default, does
  this at every start. A profile sets resolution, VRAM usage mode, ASTC recompression and decoding,
  anisotropy, the VRAM reserve and texture cache limit (both automatic) and the new sparse spill.
  It is applied only when the hardware or the profile changes (`hardware_profile_fingerprint`), so
  later changes by hand stay; on a config from before profiles only settings still at their
  defaults change, so an upgrade keeps the user's values. Manual never applies one. Apply
  Recommended Settings applies the profile after the recommended table, so a weaker or stronger PC
  is not pulled to the Balanced values. The i7-10750H / GTX 1650 4 GB / 32 GB laptop resolves to
  Balanced, which equals the first-run and recommended values. Each application logs
  `[profile] Auto -> Balanced: ...` and every setting it changed. The profile sits at the top of
  Graphics with a line under it in plain words, for example "This PC has 6 CPU cores, 32 GB of
  RAM, a 4 GB GPU, so Auto picked Balanced: 1x resolution, compressed textures and room left in
  video memory for other programs."
- **`nvn_sparse_spill_mib`** (Advanced graphics, expert): the sparse page pool's system-memory spill
  was only settable through `EDEN_NX2_NVN_SPARSE_SPILL_MIB`; -1 (Auto) keeps 512 MiB, the profile
  sets 256 MiB on Light and 1024 MiB on Quality with 32 GB, never more than 1/32 of system RAM. The
  environment variable still wins.

### Fixed

Ported from Lichii (zortos293/Lichii, GPL-3.0) build 596 to build 650; each commit cites its source.

- Shader translation: SHF.W masked 64-bit shifts with 62 instead of 63; BFE and BFI passed fields
  past bit 31 to SPIR-V; TXQ levels of a multisampled image emitted `OpImageQueryLevels` on an MS
  image; DMNMX failed on hosts without float64; I2F.F16 of a negated signed integer and
  HMUL2/HFMA2.FMZ of half operands threw; ATOM/RED INC/DEC on 32-bit words only loaded the word;
  Ampere AL2P and physical ALD/AST, double ops, SGXT, 64-bit RED and five-value TEX coordinates
  failed to translate; SPIR-V 1.3 listed shared memory in the entry point interface.
- FSR 3.1 rebuilt its resources on every dynamic-resolution change; they are reused.
- The H.264 Exp-Golomb writer shifted by -1 for `ue(0xffffffff)`.
- The 1 ms acquire drain valve was stamped before the drain and its fences, so on a back slower
  than 1 ms every poll drained again; it is stamped when that work ends (hand port of Lichii
  e08c0b3).
- `GetAddressInfo` and the OpenSSL backend used `ASSERT_OR_EXECUTE(..., continue)`, which only left
  the macro's loop; a plain check skips the entry, and `GetAddressInfo` now checks the current
  entry rather than the list head.

### Verified

Built on Linux with GCC 13: video_core (with the shader fixes above), the shader recompiler, core,
the Qt settings screens and the test suites. `tests` passes (2,181 cases, 198 skipped) and
`config_tests` passes (37 cases, 3 skipped), including the 19 `hardware_profile` and
`recommended_settings` cases, which also pass with Clang 18. The Windows build and game runs have
not been done for this change: CI must build it, and the GTX 1650 laptop must run it.

## [4.1.1] - 2026-12-05

### Fixed

- **Sparse textures no longer leave mapped tiles reading as zero when the sparse page budget is
  spent.** `SparsePagePool` stopped at a self-imposed budget of two fifths of device-local memory
  (1365 MiB on a 4 GiB card) and every tile past it stayed unbound, so the guest sampled zeroes:
  the 4.1.0 Mario Kart World log shows it fourteen times
  (`[nvn] sparse texture 8192x8192x68: out of device memory for tiles (1364 MiB of 1365 MiB in
  use); they read as zero until memory is free`), which is a missing or black piece of the frame.
  Past the device budget the pool now binds those pages on a compatible non-device-local heap
  through the allocator's existing spill path (`AllocateSparseMemory`, which until now only ran when
  the driver itself refused the allocation): the tile holds the guest's pixels and costs PCIe
  traffic instead of reading as zero. The spill is capped at 512 MiB
  (`EDEN_NX2_NVN_SPARSE_SPILL_MIB`, `0` keeps the old behaviour), blocks remember which heap placed
  them so pages freed on one heap are not accounted to the other, and the first spilled page logs
  `[nvn] sparse pages: the device budget of N MiB is spent ...`. The starved-tiles warning now
  reports the spill and fires only when the spill cap is spent as well, and the replay heartbeat's
  `sparse_pages_MB` is joined by `sparse_spill_MB`.

### Changed

- **A sparse stand-in upload encodes neighbouring tiles together.** `Recorder::RecordBcUpload`
  pays one scratch fill, one encode dispatch and one barrier pair per chunk whatever the chunk's
  size, and the sparse upload path passed one chunk per tile: Mario Kart World's lightmap atlas
  uploaded ~1068 times in 60 presents with roughly five 512x512 tiles in each, 4636 ms of GPU time
  in that window (largest single upload 352.8 ms, from the 4.1.0 log). `nvn_sparse_runs.h` groups
  the rects of one level and layer into runs — along a row, then rows stacked over the same x
  range — capped at 4 Mi texels, 2048 texels wide and tall and 64 rects per run — and the recorder
  fills the scratch with one copy per member and encodes the run once: sixteen 512x512 tiles per
  dispatch, and a scratch of at most 16 MiB. Gaps, levels, layers and rows that do not touch never
  merge, and a tile too large for a scratch image (a 64 KiB tile of a level one texel high is
  16384x1) keeps the one chunk per tile it always had (`OneRunPerRect`), so the encoded texels are
  the same.

### Verification and limitations

- `GroupSparseTileRects`, `SparseTileRectsFit` and `OneRunPerRect` are covered by
  `src/tests/video_core/nvn_sparse_runs.cpp` (14 cases, 57 assertions: adjacency, gaps,
  level/layer/row separation, vertical stacking of equal-x rows, the texel, width, height and rect
  limits, input order, empty input, single rect, an oversized rect), run with g++ 12.2 and Catch2
  3.8.1 in a standalone harness; the header includes only `common/common_types.h`.
- `src/tests/nvn/memory.cpp` gains a case for the spill: a pool of one device page and two spill
  pages binds the second page on the other heap, counts it in `SpillBytes` and not in the device
  budget, runs out of room when both are spent and returns each page to the heap it came from (it
  skips itself on a device with no non-device-local heap). The existing pool test now builds with
  `SparsePagePool::NoSpill` — its subject is the device budget — and the pool takes its cap from a
  constructor argument whose default reads `EDEN_NX2_NVN_SPARSE_SPILL_MIB`, so a test never depends
  on the environment.
- The spill accounting and the allocator's `prefer_spill` path were reviewed against
  `SparsePagePool`'s reuse/free/trim paths but the complete application was not built here (no Qt,
  Vulkan or CMake toolchain in this environment), and no game was run. The hardware check for the
  missing pieces is the next Mario Kart World log: `sparse_spill_MB` above zero with no further
  `out of memory for tiles` line, and the character select's missing tiles gone; the check for the
  upload grouping is the `BC stand-in uploads completed in presents N-M` line's GPU time over the
  same route.

## [4.1.0] - 2026-12-05

### Fixed

- **NVN2 native-async pipeline skip now requires an actual depth test and a colour write.** The
  skip decision for an unbuilt draw previously gated on the presence of a bound depth target alone,
  which let depth-only draws (every colour write masked off) and draws whose bound depth buffer was
  not depth-testing skip their wait for a native pipeline and reuse a stale pipeline. It now mirrors
  Eglantine's rule (`vk_pipeline_cache: require depth testing and a color write for the native skip`,
  PR #874): skip only when the draw both tests depth and writes at least one colour target. This
  removes the incorrect-pipeline risk on depth-only passes and matches the verified Eglantine
  behaviour; Mario Kart World's frame no longer waits on the wrong (depth-only) pipeline.
- **NVN2 barrier tracker merges transitively.** A new access bridging two previously noted
  ranges now folds in every touched same-buffer, same-direction entry as it widens, instead of
  stopping at the first. This closes missed dependency coverage when an access stitches together
  disjoint writes, preventing stale reads/writes from slipping through the barrier elision path.

### Diagnostics

- **NVN2 silent no-ops are now named and reported once per boot.** NVN entry points that the host
  intentionally has no recorded effect for now log a once-per-boot warning naming the exact call
  (`[nvn] <name>: ignored by the host (no recorded effect)`), covering debug labels/groups/markers/
  checkpoints, ZCull save/restore, tiled cache, shader scratch, discard hints, colour reduction,
  workload priorities, `SetPatchSize`, queue builder and device no-ops, and
  `nvnWindowSetNumActiveTextures`. Behaviour is unchanged (still no-ops); the change makes dropped
  guest calls observable instead of silent, so unsupported or ignored operations are diagnosable
  without a live debug session.

### Verification and limitations

- The pipeline-skip rule, barrier-tracker merge and no-op diagnostics were validated with standalone
  g++ 12 / Catch2 3.8.1 harnesses: the `MaySkipUnbuiltDraw` truth table is compile-checked by
  `static_assert`, the barrier-tracker suite passes (79 assertions in 11 cases), and every edited
  source file passes a full `-fsyntax-only` translation. The complete application was not built: the
  environment lacks the project's Qt, Vulkan and CMake toolchain.
- Replay `DrawTexture` remains an explicit `HostUnsupported` diagnostic (honest unsupported, not a
  fake success) pending a compile-checkable, visually verified implementation; see
  `docs/release-notes/4.1.0.md`.

## [4.0.0] - 2026-12-03

### Changed

- Tightened Vulkan scratch, staging and buffer-cache policies on small discrete GPUs; retry local
  allocations after pending frees and react to sparse allocation spills. Standalone ASTC decodes
  are submitted in batches, with `EDEN_NX2_ASTC_BATCH=0` available for comparison.
- Exposed the NUP decompression cache size under RAM settings. Zero keeps automatic sizing, and
  the existing environment overrides still take precedence. Adapted to this tree's streaming
  NUP cache rather than the older whole-extent cache in Eglantine PR 990.
- Updated the HOME Menu light theme, layout, selection ring and synthesized SDL audio cues. The
  per-game icon preview now preserves aspect ratio and checks cached and bundled artwork.
- Avoided diagnostic guest reads by default and require cooperative matrix support for the game
  DLSS network unless explicitly overridden.

### Verification and limitations

- The VRAM policy, HOME navigation, texture memory, eviction age and sparse spill report tests
  were compiled with g++ 12 and Catch2 3.8.1 (353 assertions in 21 cases passed). The complete
  application was not built: the environment lacks the project's Qt, Vulkan and CMake toolchain.
  No game, GPU timing or visual/audio comparison was run. Performance and rendering changes need
  validation on the target hardware. Host-spilled memory is not yet included in texture-cache
  accounting: non-local VMA heaps also contain ordinary staging allocations and cannot safely be
  treated as spill-only memory.

## [3.9.0] - 2026-12-03

### Changed

- A render pass's closing barriers now carry only the accesses and stages of each attachment's
  aspect: a color attachment's barrier no longer lists depth/stencil accesses, a depth attachment's
  no longer lists color accesses, a depth-only pass no longer waits on color output and a
  color-only pass no longer waits on the fragment tests. From Eglantine-Community/Eglantine
  `7bce7bfb3` (NX2 performance passes 1-3), as
  `src/video_core/renderer_vulkan/end_renderpass_barriers.h`, which `Scheduler::EndRenderPass` now
  uses instead of building the barriers inline. One deliberate difference: the depth/stencil
  barrier keeps the shader-write access that commit drops, so a compute shader that later writes a
  depth image as a storage image is still ordered behind the pass. Verified by
  `src/tests/video_core/end_renderpass_barriers.cpp`, built with g++ 12.2 and clang 22.1.8
  (`-Wall -Wextra -Werror`) and run under Catch2 3.13.0. `vk_scheduler.cpp` itself was not compiled
  here, and no game was run.
- Command list page copies take one barrier pair per batch instead of one before and after every
  4 KiB page copy: a dispatch that copies about 56 list pages ran about 112 pipeline barriers
  (zortos293/Lichii `e981517df`, #2797). The batch's pages and their staging copies do not
  overlap, so one `PreCopyBarrier` before them and one `PostCopyBarrier` after keep the same
  ordering against the work around them. A test in
  `src/tests/video_core/buffer_cache_ports.cpp` covers it; it has not been built or run yet.
- A uniform buffer slot whose bytes change on every bind is read from guest memory straight into
  the stream allocation instead of through a 4 KiB scratch copy (zortos293/Lichii `4aa0ca5d9`,
  #2886). The last bind of a cooldown, and every bind while `EDEN_NX2_UBO_KEEP_VERIFY` is on, still
  take the snapshot that keeps and their verification compare against. Verified by
  `src/tests/video_core/uniform_stream_reuse.cpp`, built and run as above, including the new
  direct-upload case.
- Batched constant buffer uploads skip the per-word instance-loop and fast-draw classification
  (zortos293/Lichii `4be1cfa52`, #2883). The batched path only carries `CB_DATA[i]`, which is
  never an instance loop method and is always a fast draw parameter, so both classifications gave
  the same answer for every word it handles. Not compiled here: `maxwell_3d.h` needs the whole
  project.
- The fence thread no longer waits for a read download the host GPU has not run while it pops a
  released fence's flushes with a cache lock held (zortos293/Lichii `9701b9ca2`, #2536). Waiting
  there waited for the GPU back thread, which may be waiting for the same lock. The read is left
  for its reader or a later pop. A test in `src/tests/video_core/buffer_cache_ports.cpp` covers
  it; it has not been built or run yet.
- `veshiru-windows.profdata` is unchanged: 3.9.0 ships the profile 3.8.3 shipped. No instrumented
  run was possible where this was written.

### Added

- `VESHIRU_PGO_USE=<profile>` applies the PGO profile with the flags the release workflow passes
  through `CMAKE_C_FLAGS`/`CMAKE_CXX_FLAGS`, so a local profile build is optimized the way the
  published one is, and `VESHIRU_PGO_BUILD=AUTO` names it `veshiru-pgo`. A missing profile is a
  configure error, a non-Clang compiler warns and builds without one, and `VESHIRU_PGO_USE` with
  `VESHIRU_PGO_GENERATE` is refused. Verified by configuring with cmake 4.5.1 and clang 22.1.8:
  the flags reach the compiler and each of those three paths behaves as described. The
  `clang-cl`-only `-Wno-error=backend-plugin` was checked for presence, not by a `clang-cl` build.
- The release workflow reads `veshiru-windows.profdata`'s summary with `llvm-profdata show` from
  the pinned LLVM before it configures, and fails when the tool cannot read the profile or reports
  no functions or a maximum function count of zero. It warns under 50,000 functions (the committed
  profile has 77,537), and writes the SHA-256, the tool's exit code and the counts to the job
  summary and to a check annotation. Because the committed `veshiru-windows.profdata` has 8-byte
  alignment padding between hash-table buckets (`clang-cl -fprofile-use` looks up buckets by
  offset and ignores inter-bucket padding, whereas `llvm-profdata show` walks the payload
  sequentially via `OnDiskIterableChainedHashTable::data_iterator` and crashes with
  `STATUS_ACCESS_VIOLATION` / exit code 139 if inter-bucket padding is present), the step compacts
  a temporary copy before running `llvm-profdata show` while keeping the tracked file untouched
  for `sccache`; the per-function audit stays in `tools/windows/merge-pgo-profiles.ps1`.
- `tools/windows/merge-pgo-profiles.ps1` prints the merged profile's SHA-256 and warns under the
  same floors (`-MinTotalFunctions`, `-MinHotFunctions`; `-StrictCoverage` makes both errors).
- `tools/windows/pgo-train.ps1` runs the documented retraining steps in one go: instrumented
  build, one launch per named session with `LLVM_PROFILE_FILE` set for it, then the merge. Neither
  this script nor the merge script was executed where it was written (no PowerShell, no
  `llvm-profdata`).

## [3.8.3] - 2026-12-03

### Fixed

- Veshiru opens again. `MainWindow::UpdateMenuIcons` set an icon on a null action on every launch:
  the list of menu icons was a fixed-size array of 57 entries, and #49 removed the
  `action_Launch_Nx2Flow` entry without lowering the count, so the last element was
  `{nullptr, nullptr}` and the loop called `QAction::setIcon` on it. The process ended with an
  access violation inside `Qt6Gui.dll` before the window was shown. The size of the list now comes
  from its entries, so removing one cannot leave a null action behind.
- Located from the 3.8.2 crash log: the fault is a read at address `0x8` in `Qt6Gui.dll+0x4148e6`,
  which is `QAction::setIcon`; its first instruction reads `this->d_ptr`, at offset 8 of the
  action, with a null action. The three `veshiru.exe` frames above it are `UpdateMenuIcons`,
  `UpdateUITheme` and the `MainWindow` constructor. Verified by compiling the function against
  stand-ins: the 3.8.2 code sets an icon on one null action, the new code on none. Not yet run on
  the Windows machine that reported the crash.
- The start-up path no longer assumes that Qt lists a screen. `MainWindow::SetDefaultUIGeometry`
  read the geometry of the primary screen without checking it, and the borderless fullscreen path,
  the Configure dialog sizing, the software keyboard and the overlay dialog read a screen the same
  way; each now falls back to a usable value and the window keeps its default size. Qt 6.8.3
  tolerates a session without a screen when it creates a window, so these were the only such reads
  left in the start-up path. Verified against null and present screens on the host.

### Changed

- A build that uses a PGO profile now names itself `veshiru-pgo` in the window title and the About
  dialog, and its startup log line ends with `| PGO`, so the profile build can be told apart from
  the plain one. The release workflow configures its profile build with `-DVESHIRU_PGO_BUILD=ON`;
  `VESHIRU_PGO_BUILD=AUTO` (the default) detects `-fprofile-use` or a `*-pgo` build platform.

## [3.8.2] - 2026-12-03

### Changed

- Archived the nx2-flow Switch 1-style HOME Menu option (`Tools > Launch Applet` and
  `Configure > System > Applets`), making the Switch 2-inspired HOME Menu the custom HOME frontend.
- Redesigned the custom HOME Menu (`QtHomeMenuDialog`) to match the Switch 2 HOME Menu layout
  across both Dark and Light themes: user profile badges, status cluster, clean square game tiles
  with empty placeholder slots, iridescent gradient focus ring, floating game-card title,
  bottom handheld/player LED and `(+) Options  (A) OK` footer, and the 10-icon Switch 2 dock pill.
- Pressing System Settings in the Switch 2 HOME Menu dock toggles Light and Dark themes live
  (`UISettings::values.switch2_home_dark_theme`), and pressing Album opens Veshiru's Screenshots
  Album viewer (`ScreenshotsDir`) with grid browsing, full-screen preview, and folder access.

## [3.8.1] - 2026-12-02

### Added

- Added a separate firmware-free Switch 2-inspired HOME Menu with a dark tile row, profile,
  controller navigation and a functional dock for game options, filtering, favorites and settings.
  It is a custom frontend, not Nintendo's firmware HOME; firmware services and features such as
  the eShop are not reproduced, and encrypted games may still need keys.

### Changed

- Expanded nx2-flow controller shortcuts for game options, styles, categories, themes and favorites;
  game-sheet actions can now be selected with a controller or keyboard.
- Corrected handheld stick input in frontend controller navigation and retained HOME selection
  across game-list refreshes.

## [3.8.0] - 2026-12-02

### Changed

- Removed the launch-time shader precache question. Legacy Ask configurations now start without
  automatic precaching; Always and the manual game-list precache action remain available.
- Made nx2-flow directly accessible from Tools > Launch Applet, including without firmware.
- Gave Joy-Con 2 mouse capture its own configurable Ctrl+Shift+F9 hotkey, distinct from mouse
  panning, and release capture when the render target closes.
- Removed black backgrounds from loading-screen labels and reset loading state between games.
- Supplied firmware HOME Menu applets with the game-list artwork as a bounded JPEG snapshot,
  leaving game files unchanged; refreshed artwork is picked up on the next applet launch.
- Clarified common graphics and shader settings and the trade-offs for asynchronous shaders.

### Known limitations

- Mario Kart World photo-mode loading and in-game shader artifacts remain unresolved. No general
  in-game performance improvement is claimed.
- HOME artwork, mouse capture and applet behavior still need end-to-end verification on affected
  systems; these changes are not confirmed fixes for every setup.

## [3.7.0] - 2026-12-01

### Added

- **Optional nx2-flow Switch 1-style HOME Menu applet (`home_menu_applet_mode`).** Ported from
  `Olmectron/nx2-flow` into a dedicated `QtHomeMenuDialog` (`src/veshiru/applets/qt_home_menu.*`)
  registered under *Configure > System > Applets > HOME Menu* (`Settings::values.home_menu_applet_mode`).
  Selecting *Custom frontend* enables *Tools > Launch Applet > Home Menu (nx2-flow)* and
  `-qlaunch` without requiring installed firmware, defaulting to the Switch 1-style horizontal
  HOME Menu (`Home` style with pulsing blue/cyan focus ring, profile badge, category filters,
  bottom circular action dock, and `X` Game Sheet) while allowing live switching between `Home`,
  `Shelf`, `Coverflow`, `Grid`, and `Carousel` styles and `Veshiru Blue`, `Switch Dark`, and
  `Switch Light` themes (`UISettings::values.nx2_flow_style`, `UISettings::values.nx2_flow_theme`).
- **Automatic 3.7 icon replacement with Satsuma's icon handling.** On first launch of 3.7
  (`UISettings::values.icon_migration_version < 370`), Veshiru clears legacy `cache/game_list` and
  `cache/artwork` caches (`GameListParseCache::Invalidate`) and prioritizes Satsuma's bundled icons
  and boxart (`ReadBundledGameIcon`, `QtCommon::Boxart::FindCover` / `Prefetch` with `MaxQueued`
  raised from 32 to 256) even when titles already contain Control NCA icons, using Control NCA
  icons only as an immediate visual fallback until downloaded covers arrive
  (`src/qt_common/game_list/worker.cpp`, `src/qt_common/util/boxart.cpp`,
  `src/veshiru/main_window.cpp`).

### Changed

- **Veshiru Deep Current blue UI/UX overhaul.** Unified remaining legacy-styled surfaces with the
  Deep Current blue palette (`#060D18` / `#0A1526` / `#0E2140` / `#4FA8FF` / `#5FE1FA` / `#EDF6FF`),
  updating `LoadingScreen`, `GameListSearchField` (`SearchFilterCloseButton`), `VeshiruNameDelegate`,
  `GetDefaultIcon`, `GameCard` elevation/selection borders and favorite badges, `OverlayDialog` /
  `QtSoftwareKeyboardDialog` and connected-controller indicators in `style.qss`, and
  `WhatsNewDialog` (`Version = 3`). Also restored `Frame Generation` under *Graphics* and the
  `Performance` (*GPU*, *Shaders*, *RAM*) tabs to `ConfigureDialog::PopulateSelectionList()`.
- **Auto-update now automatically removes previous-version backups.** Both `veshiru-updater.exe`
  (`src/updater/main.cpp`) on Windows and `UpdateDialog::InstallInPlace`
  (`src/veshiru/updater/update_dialog.cpp`) on Linux AppImage now call
  `UpdateInstaller::RemovePreviousVersion` immediately after a successful install/swap so
  `.update-backup` and `<APPIMAGE>.prev` backups do not accumulate on disk.

### Removed

- **Removed `Shelf View` from the main game list.** Removed `Settings::GameListMode::ShelfView`,
  `GameShelf` / `GameShelfDelegate` (`src/veshiru/game/game_shelf*`), and the `action_Shelf_View`
  menu action, safely falling back persisted `ShelfView` configurations to `TreeView`
  (`src/veshiru/game/game_list.cpp`, `src/veshiru/main_window.cpp`).

## [3.6.0] - 2026-11-30

### Added

- **Shelf View (nx2-flow style).** `Settings::GameListMode::ShelfView`, a new flat game list mode in
  *View > Game List Mode* that renders game covers as 3D cases on a reflective shelf with a
  center-selected cover, page counter and controller-style action bar (Play/Flip/Options/Shelf)
  using Veshiru's Deep Current blue palette (`src/veshiru/game/game_shelf.h/.cpp`,
  `src/veshiru/game/game_shelf_delegate.h/.cpp`). The existing Tree, Grid and Carousel views are
  unchanged; the new mode is wired through `GameList::SetupViews`, `ResetViewMode`,
  `UpdateIconSizes` and the `action_Shelf_View` menu entry.

### Fixed

- **Unbound storage image descriptors no longer pass VK_NULL_HANDLE.** When a draw or dispatch
  leaves a storage image slot empty (e.g. mipmap generation programs that bind slots only up to
  the last level used), the Vulkan descriptor previously held `VK_NULL_HANDLE`, which could cause
  validation errors, dropped dispatches or GPU faults depending on the driver. `DrawResources` now
  creates a 1x1 `VK_FORMAT_R32_UINT` storage image in `GENERAL` layout
  (`NullStorageView`, `dummy_storage_image`) and binds it to unbound storage slots, so the
  descriptor set is well-formed and writes to unused slots land harmlessly (ScarletNX
  `vk_null_storage` approach, `src/video_core/renderer_vulkan/nvn/nvn_draw_resources.*` and
  `nvn_draw_descriptors.cpp`).

## [3.5.4] - 2026-11-30

### Added

- **Per-title save data import from other emulators, portable folders, and save backups.** Right-clicking
  any title in the game list (`Import Save Data...`, hidden while that title is running) or using the
  Data Manager's `Saves` tab opens `SaveImportDialog`, ported from Satsuma (`FilDev/Satsuma`) and
  extended for Veshiru (`Common::FS::SaveImport`, `src/common/fs/save_import.h`,
  `src/common/fs/save_import.cpp`, `src/veshiru/save_import_dialog.h`,
  `src/veshiru/save_import_dialog.cpp`; unit-tested in `src/tests/common/save_import.cpp`). It scans
  Veshiru (including other profile folders, the `0000000000000000` no-profile/device folder, and
  `<title_id>.backup-<YYYYMMDD-HHMMSS>` folders), Eglantine, Satsuma, Eden, Lichii, Nemyu, yuzu,
  suyu, sudachi, citron, torzu, and Ryujinx (`bis/system/save/8000000000000000/0/imkvdb.arc` and
  `system/Profiles.json`), or any folder chosen via `Browse Folder...` (`nand`, `user/nand`, or a
  direct save directory). Before copying into the chosen Veshiru profile, any existing save at the
  destination is moved aside to `<title_id>.backup-<YYYYMMDD-HHMMSS>` and restored automatically if
  the copy fails; backup entries can also be restored or deleted directly from the dialog.
- **Previous auto-updated version cleanup (`Delete Previous Version...`).** In-place updates keep a
  rollback copy of the replaced build (`.update-backup` on Windows, `<APPIMAGE>.prev` on Linux) that
  `Help -> Restore Previous Version...` can roll back to, but previously provided no way to reclaim
  that disk space (`UpdateInstaller::HasPreviousVersion`, `UpdateInstaller::PreviousVersionSize`,
  `UpdateInstaller::RemovePreviousVersion`, `src/frontend_common/update_installer.h`,
  `src/frontend_common/update_installer.cpp`; unit-tested in `src/tests/common/update_installer.cpp`).
  Both `Help -> Delete Previous Version...` (shown whenever a rollback copy is present) and the Data
  Manager header now display the rollback backup's size and remove `.update-backup` or `<APPIMAGE>.prev`
  while preserving `install-manifest.txt` and current user data.
- **Upgraded Data Manager with storage summary, new categories, and per-item management.**
  `Tools -> Data Manager` (`src/frontend_common/data_manager.h`,
  `src/frontend_common/data_manager.cpp`, `src/veshiru/data_dialog.h`,
  `src/veshiru/data_dialog.cpp`) now shows a storage header with total Veshiru data usage, free disk
  space on the data volume (`DataManager::GetDiskSpace`), and previous-version rollback size; adds
  `Dumps`, `Screenshots`, `SDMC`, and `Logs` tabs alongside `Saves`, `Shaders`, `User NAND`,
  `System NAND`, and `Mods`; lists individual per-title/per-folder items with resolved application
  names, types, modification timestamps, and sizes (`DataManager::ListDataDirEntries`); and supports
  opening or deleting individual items (`DataManager::RemoveDataEntry`, sandboxed to its category
  root) as well as restoring or bulk-deleting save backups (`DataManager::ClearSaveBackups`).

### Fixed

- **`DataManager::ReadableBytesSize` out-of-bounds unit index and unguarded directory iteration.**
  `ReadableBytesSize` clamped `digit_groups` to `units.size()` instead of `units.size() - 1`, and
  `DataDirSize` iterated without `std::error_code` or `skip_permission_denied`, throwing on
  inaccessible entries or missing directories (`src/frontend_common/data_manager.cpp`).

## [3.5.3] - 2026-11-30

### Changed

- **A decrypted firmware package is recognised as reading without keys.** Orchid's Home Menu
  runs on firmware its users hold no keys for, which its reader accepts only in decrypted form
  (DNCA: plaintext header and sections, "as produced by game converters"); Veshiru's reader has
  taken that form keylessly all along, but the installer still warned "the firmware NCAs will be
  copied without being catalogued" whenever no keys were installed. It now opens the package's
  NCAs first and warns only when none of them reads; the `Firmware package:` log line says which
  (`readable without keys` or `needs decryption keys`). The encrypted Ounce 23.0.1 package from
  THZoria is the latter in every emulator: Orchid's key manager, installer and NCA reader are
  the stock Eden ones, its Home Menu is the NAND qlaunch (`QLaunchNx2`, 0400000000001000, the id
  `ToSwitch2SystemTitleId` maps the Switch 1 HOME applet to), and its keyless Switch 2 runs are
  decrypted NUP/loose dumps (`NX2_NOTES.md`: "no keys or firmware installed").
  `src/qt_common/util/content.cpp`.

## [3.5.2] - 2026-11-30

### Added

- **A firmware package names its console before any key is needed.** Packages in the Ryujinx
  layout (Ounce 23.0.1 among them) carry each title's meta as a plaintext `.cnmt` beside its
  `.cnmt.nca`; the installer read only `.nca` files and threw that away. It keeps the meta files
  now and reads the platform byte of their title ids (`FirmwareManager::GetTitlePlatform`,
  `src/frontend_common/firmware_manager.h`; unit-tested in `src/tests/core/switch2_system_title_id.cpp`),
  so an install no key can read still ends with "Switch 2 firmware" in the dialog and the log,
  with the number of system titles, instead of a generic "could not read" (`DescribePackagePlatform`
  and the `%1` in the `FwInstallCopiedUnreadable` text, `src/qt_common/util/content.cpp`,
  `src/qt_common/qt_string_lookup.h`). The catalogue's answer replaces it whenever the NCAs do
  read. Checked against the Ounce 23.0.1 file list: 149 content NCAs, 150 `.cnmt.nca`, 150
  plaintext `.cnmt`, every meta NCA with a twin.
- **The log settles "another key" from "a layout we do not know" after a rejected install.** The
  Ounce 23.0.1 test of 3.5.1 (149 of 149 NCAs status 12, every header decrypting under the
  installed Switch 1 `header_key` to the same `32 2d 40 c1`) leaves that open. `NcaReader` now
  keeps the header storage it decrypted even when the magic check rejects it
  (`ReadDecryptedHeader`, `src/core/file_sys/fssystem/fssystem_nca_reader.cpp`),
  `NCA::GetDecryptedHeader` hands the 0xC00 bytes out, and `RegisterFirmwareMetaFromLooseNcas`
  scans them for a system title id anywhere (`FirmwareManager::FindSystemTitleIdInHeader`,
  unit-tested) and for the `NCA` magic. Either found: the key is right and only the layout is
  new; neither: another console's key. Orchid (MythosOfs/Orchid, an Eden-derived Switch 2
  emulator) was read end to end for a keyless firmware path and has none: its key manager
  knows the Switch 1 key names only, its installer and NCA reader are the stock Eden ones, and
  its keyless Switch 2 runs are decrypted NUP/loose dumps; its Home Menu needs firmware plus
  console keys like anyone's.

### Fixed

- **AES-XTS keys whose two halves are equal no longer trip the cipher init.** OpenSSL 3 refuses
  to *encrypt* with such a key and `AESCipher` asserted on the failed init; nothing in Veshiru
  encrypts with an XTS key, so that context is now left unkeyed instead (Orchid carries the same
  fix, hit with a dumped Switch 2 key file). `src/core/crypto/aes_util.cpp`.

## [3.5.1] - 2026-11-30

### Fixed

- **The Switch 2 system title id mapping never matched anything.** `ToSwitch2SystemTitleId` and
  the three other places that normalize the platform byte (`IsSystemAppletProgramId`, the applet
  naming in `Core::System::Load`, the applet table lookup in `MainWindow::LaunchFirmwareApplet`)
  masked with `0x00FFFFFFFFFFFFFFFF`, an all-ones 64-bit mask: the `0x01` platform byte was never
  cleared and `0x01 | 0x04` produced `0x05...` ids. `IsSystemAppletProgramId` therefore always
  returned false and the HOME applet, the SystemVersion archive and every other Switch 2 system
  title was looked up as `0500000000010000` and friends, so the Switch 2 support of 3.5.0 could not
  resolve a single Switch 2 system title. The mask is one named constant now
  (`FileSys::TitleIdWithoutPlatformMask`, `src/core/file_sys/common_funcs.h`) and a unit test
  pins both helpers (`src/tests/core/switch2_system_title_id.cpp`; it fails against the 3.5.0
  headers).

### Added

- **Firmware is labelled Switch 1 or Switch 2 wherever its version is shown.** Both consoles'
  firmware share version numbers; the system titles' platform byte tells them apart.
  `FirmwareManager::GetFirmwarePlatform` reads it from the catalogued presence markers and the
  install result, the install log and the status bar label read `23.0.1 (Switch 2)` and so on
  (`src/frontend_common/firmware_manager.h`, `src/qt_common/util/content.cpp`,
  `src/veshiru/main_window.cpp`).
- **An NCA the header key cannot read says what the key made of it.** `NcaReader` keeps the magic
  the header decrypted to even when it fails the check (`GetDecryptedMagic`,
  `src/core/file_sys/fssystem/`), `NCA` exposes it (`GetDecryptedHeaderMagic`,
  `src/core/file_sys/content_archive.*`), and the firmware installer logs, per unreadable NCA,
  the file's leading bytes, the size, the status, whether the header key is installed and what it
  decrypts the header to, plus a per-status summary. NCA3 garbage under an installed Switch 1
  header key is the signature of a dump encrypted with another console's keys (Switch 2 firmware
  under Switch 1 keys); NCA3 under a missing key is keys older than the firmware.

### Changed

- **Installing firmware no longer requires keys, and keys installed later are enough.** The key
  check in front of the install is gone: the NCAs are copied into NAND whatever the keys can read,
  catalogued as far as the keys allow, and an install that leaves nothing readable ends with a
  warning ("Firmware Files Installed") that explains the two causes — no or old keys, or Switch 2
  firmware, which official Switch 2 NCAs can only be read with keys dumped from a Switch 2 —
  instead of a failure. Firmware copied unread is registered on the next firmware check (startup,
  after installing keys) when the keys installed since can read it, so it never needs
  reinstalling (`QtCommon::Content::RecoverUnregisteredFirmware`,
  `src/qt_common/util/content.*`, `src/veshiru/main_window.cpp`, `docs/user/QuickStart.md`).

## [3.5.0] - 2026-11-29

### Added

- **Switch 2 firmware (Ounce 23.0.1) is accepted and the Switch 2 HOME applet boots.** Veshiru
  knew only the Switch 1 system title ids: `CheckFirmwarePresence` looked for the Switch 1 Mii Edit
  applet and gave up, `GetFirmwareVersionImpl` knew only the Switch 1 SystemVersion archive
  (`0100000000000809`), and the frontend would not hand the Switch 2 HOME applet to the
  emulator at all. Installing Ounce 23.0.1 "succeeded", then the frontend reported "No firmware
  available" and the synthesized 23.0.0-4.0 archive was served for everything. The inventory is
  the same on Switch 2 with the platform byte set to 0x04, so the ids are derived now:
  - `FileSys::ToSwitch2SystemTitleId` (`src/core/file_sys/common_funcs.h`) derives the 0x04 id of a
    Switch 1 system title, and `IsSystemAppletProgramId` (`src/core/hle/service/am/am_types.h`)
    names an applet in either platform byte.
  - Firmware presence is proven by the Mii Edit applet, the HOME applet or the SystemVersion
    archive, in either platform byte (`src/frontend_common/firmware_manager.h`).
  - The firmware version is read from the installed SystemVersion archive in either platform byte;
    an installed but unreadable Switch 2 archive returns an error instead of reporting the
    hardcoded Switch 1 23.0.0-4.0 (`src/core/hle/service/set/system_settings_server.cpp`). A null
    archive no longer reaches `ExtractRomFS`/`romfs->GetFile`.
  - The HOME applet and every system applet resolve to their Switch 2 NCA: the bis lookup, the
    applet table (platform byte normalized), the process creation fallback
    (`src/core/hle/service/am/process_creation.cpp`) and the Switch 2 program detection
    (`FindSwitch2Program` reads a whole NCA, `src/core/core.cpp`) all understand the 0x04 ids.
  - Switch 1 synthesized archives answer for their Switch 2 ids (fonts, time zones), and Switch 2
    ids with no synthesized counterpart still serve an empty archive
    (`src/core/file_sys/system_archive/system_archive.cpp`).
  - The HOME menu's Switch 2 games keep working: a Switch 2 applet process counts as a system
    applet process for the `0x01F0...` aliasing, and system applets are excluded from the game
    list, the manual registration and the desktop applets the way Switch 1 applets always were
    (`src/core/hle/service/ns/home_menu_alias.h`, `application_manager_interface.cpp`,
    `src/qt_common/util/content.cpp`, `src/veshiru/main_window.cpp`, `src/veshiru_cmd/veshiru.cpp`,
    `src/android/app/src/main/jni/native.cpp`).

### Fixed

- **A firmware install that leaves nothing readable behind is no longer reported as a success.**
  After the reset and copy, the install verifies what it placed; when a dump's NCAs cannot be
  catalogued (keys older than the firmware) or are recorded as nothing, the install used to
  report success anyway. The catalogue is checked now, the verification step logs how many NCAs
  it actually checked, and the install ends with an explicit "firmware copied but unreadable"
  message instead (`src/qt_common/util/content.cpp`, `src/qt_common/util/content.h`,
  `src/qt_common/qt_string_lookup.h`, `src/frontend_common/content_manager.h`).
- **An installed meta-less firmware is registered from its loose NCAs.** When a dump carries no
  usable meta (`.cnmt`) NCAs (or they cannot be opened), the fresh catalogue lists zero entries
  and the firmware would be invisible; the install writes synthetic `yuzu_meta/SystemUpdate_*.cnmt`
  records from the copied hash-named NCAs (the real meta NCAs still win whenever they exist) and
  re-creates the content providers (`src/qt_common/util/content.cpp`).
- **Switch 2 system applets no longer trip the event fail-safe or the applet identity stubs.**
  `SignalEvent`'s best-effort handling covers the Switch 2 applet range as it does the Switch 1
  one; the applet identity stubs report the running applet's own id instead of a hardcoded
  Switch 1 HOME id (`src/core/hle/kernel/svc/svc_event.cpp`,
  `src/core/hle/service/am/service/library_applet_self_accessor.cpp`).
- **Rebooting from the Switch 2 HOME applet recognizes the HOME applet.** `StartRebootSequence`
  and the frontend relaunch callback treat the 0x04 HOME id the same as the Switch 1 one, and on
  a reboot the applet the caller asked to relaunch is the one relaunched
  (`src/core/hle/service/am/service/global_state_controller.cpp`, `src/veshiru/main_window.cpp`).

### Good to know

- Ounce 23.0.1 needs decryption keys that can read Switch 2 NCAs; keys dumped from a Switch 1 /
  firmware 19 dump cannot. With keys older than the firmware the install now fails with a
  message that says so instead of "successfully installing" something invisible, and launching
  reports the firmware as present but unreadable instead of missing.
- The hardcoded synthesized fallback still reports "23.0.0" for the SystemVersion archive; the
  archive installed from the firmware dump is read whenever it exists and is the version the
  emulator reports then.
- Build verification for this release happens in Windows CI. The end-to-end check that matters —
  installing Ounce 23.0.1 and launching the HOME menu — needs a Switch 2-capable key set on your
  machine; please report what happens when you launch the HOME menu after installing 23.0.1.

## [3.4.0] - 2026-11-28

### Added

- **A Performance page collects the Nx2 launch switches and the cache and memory options.** The
  page lists the switches as checkboxes for NVIDIA, AMD, Intel and macOS hardware, each with the
  status the primary graphics device and the OS give it (Recommended, Optional, Unsupported, Set by
  environment) and a note that says when the device is not the one the flags were chosen for.
  *Select Recommended* ticks every flag that works with the configuration. Ticked lines are written
  into a marked block of `nx2_switches.txt` (`%APPDATA%\veshiru`, a portable `user\` folder, or the
  copy next to `veshiru.exe`), which the frontend reads at startup and applies as environment
  variables (`src/veshiru/configuration/configure_performance.cpp`, `src/veshiru/nx2_switches.h`);
  a variable already in the real environment wins, later files override earlier ones, and lines
  outside the block are left alone. Shaders and RAM have their own tabs in the same area
  (`Performance::State::Apply`), and the page says that the switches are read at start.
- **Frame generation has a page of its own.** The settings that steer frame generation and
  presentation leave the Graphics tab for *Configure > Frame Generation*, which collects them by
  the id the configuration builder gives them (`ConfigureFrameGeneration::IsFrameGenerationSetting`)
  so the ordering and the per-game translations stay the builder's
  (`src/veshiru/configuration/configure_frame_generation.cpp`).
- **`prefer_3d_vcache` (CPU page, on).** On Windows a processor whose cores fall into two L3 cache
  domains of different sizes (a Ryzen X3D part) is laid out from the cache sizes:
  `Common::MakeCpuThreadLayout` gives the guest threads and the GPU back thread the larger domain
  and background work the other one, instead of pinning from the core list alone
  (`src/common/cpu_layout.h`, `src/common/windows/cpu_layout.cpp`, wired from
  `Common::ThreadPool` in `src/common/thread.cpp`). A machine without two domains keeps the
  existing plan. `EDEN_NX2_CPU_LAYOUT` overrides it for one session.

### Fixed

- **A Nunchuk and another extension are told apart.** The Wii Remote driver read the six extension
  bytes of every report as Nunchuk data whenever the report carried them, so a Classic Controller's
  or Motion Plus's bytes could land on the Nunchuk stick and C/Z. `Wii::HasNunchukData` now requires
  an identified Nunchuk, and a connected Nunchuk keeps its last stick and button state in reports
  that do not carry extension data (`src/input_common/helpers/wii_remote_protocol.h`,
  `drivers/wii_remote.cpp`).
- **A released remote stops moving.** Releasing a remote now clears its published motion and its
  pointer state and restarts the freshness clock, so a disconnect no longer leaves the emulated
  controller with the last accelerometer or pointer sample (`WiiRemote::ReleaseController`).
- **Joy-Con 2 mouse motion reaches every consumer once.** `Mouse::RelativeMove` returns the scaled
  delta and the HID report, the right-stick fallback and the gyro mapping use that same value,
  instead of the HID path scaling the host motion a second time against the fallbacks
  (`src/input_common/drivers/mouse.cpp`, `mouse.h`).
- **The application icon is the Veshiru icon everywhere.** `dist/veshiru.ico` is generated from
  `dist/branding/veshiru_icon.png` at every size Windows asks for, including the 20 px and 40 px
  steps of 125 % and 150 % scaling, and the About dialog looks the theme icon up under the Veshiru
  name instead of the inherited Eden one before it falls back to the embedded file
  (`src/veshiru/about_dialog.cpp`, `src/veshiru/veshiru.qrc`).

### Deferred

- **The renderer work planned for this release is not in this build.** The named `Nx2Perf` switches,
  the split GPU thread and its write tracker, the native uniform banks, the image allocation pool
  and `PlainUnswizzle`, the texture-cache budget check, the pipeline fast cache and the misaligned
  storage-access split are not merged here: they call APIs this tree does not have, and they would
  have shipped as an unbuildable release. They stay on the release branch for a later version, and
  nothing in this build reads `EDEN_NX2_SPLIT` or `EDEN_NX2_PERF*` that did not already.

## [3.3.0] - 2026-11-26

### Added

- **Bluetooth Wii Remote driver (RVL-CNT-01 and RVL-CNT-01-TR).** A new SDL HIDAPI driver
  (`src/input_common/drivers/wii_remote.cpp`, `helpers/wii_remote_protocol.cpp`) enumerates remotes by
  VID `0x057E` / PID `0x0306` or `0x0330`, sets the data-reporting mode (`0x37` accelerometer +
  extension, `0x35` accelerometer + IR + extension), and publishes buttons, the accelerometer as
  motion, and the Nunchuk (stick on the left stick, C/Z on ZL/ZR). LEDs and rumble follow the
  emulated controller through the `{0x11, {leds << 4} | rumble}` and `{0x10, rumble}` builders, the
  extension is identified with `{0x17, 0x04 | rumble, 0xA4, 0x00, 0xFA, 0x00, 0x06}`, and the IR
  camera is enabled with `{0x13, 0x04}` / `{0x1A, 0x04}` so the pointer can be published as the
  right stick. The remote alternates between accelerometer + extension and accelerometer + IR +
  extension reports because a Bluetooth packet cannot carry all three. Off by default
  (`enable_wii_remote_driver=false`); the boot manager registers and releases the driver around game
  start and stop, and the driver is torn down before core shutdown. The IR and accelerometer report
  builders and their tests are in `src/tests/input_common/wii_remote_protocol.cpp` (7 cases, passing).
- **Joy-Con 2 mouse mode for the host mouse.** `Mouse::RelativeMove` now converts host motion into
  the Joy-Con 2 mouse's `delta_x`/`delta_y` (`src/input_common/drivers/mouse.cpp`,
  `helpers/mouse_mode.h`) with a deadzone, a 10-400 % sensitivity (`joycon2_mouse_sensitivity`,
  `u16`), optional vertical inversion (`joycon2_mouse_invert_y`), and an optional right-stick
  projection for games that only read sticks (`joycon2_mouse_stick_fallback`). The mouse is captured
  only after a click in the render window and released with Ctrl+F9; the virtual cursor stays inside
  the screen and `HID::Mouse::OnUpdate` clamps the deltas to ±2047. Sensitivity is applied in exactly
  one place (`Mouse::RelativeMove`), so the stick fallback sees the same scaled motion, and the
  sign convention stays positive `dx` → +x, positive `dy` → -y. Off by default
  (`joycon2_mouse_enabled=false`). `src/tests/input_common/mouse_mode.cpp` covers the chain (5
  cases, passing).

### Changed

- **Bundled icons and downloaded box art match Satsuma's icon handling.** The game list now resolves
  a game's picture in this order: a bundled icon compiled from `dist/game_icons/<program ID>.png`,
  the game's own Control NCA icon (or the cached HD artwork sidecar), a bundled
  `dist/boxart/<program ID>.png`, a cover already in `cache/boxart.pack`, and finally a background
  download from Nemyu's box-art repository and Eden's, tried by the cover slug of the Switch 2 title
  table (`dist/switch2_titles.json`, `:/switch2_titles.json`) or slugified from the title
  (`qt_common/util/boxart.cpp`). Covers are stored zstd-compressed in a single `SBXP` version 1 pack
  (`cache/boxart.pack`) with a duplicate slug replacing the earlier record and a truncated tail
  ignored then overwritten; downloads are throttled to 32 queued slugs, one attempt per slug per
  session, with 3 s connect / 5 s read timeouts, certificate and hostname verification, an 8 MiB
  cap, and the image magic checked before a cover is accepted. Saved covers are posted to the game
  list's thread and applied to the row that holds the matching slug, so the tree, grid and carousel
  fill in without a rescan; a row rebuilt from the parse cache looks in the pack again
  (`GameListItemPath::ApplyCover`, `GameListWorker::BuildRow`, `GameListModel::ShowCover`).
  `QtCommon::Boxart::Shutdown()` runs from `~MainWindow` so the download thread is joined at exit.
  The bundled icons/box art are picked up by a configure-time glob and compiled into the executable
  (`src/veshiru/CMakeLists.txt`), so dropping a PNG in `dist/game_icons` or `dist/boxart` is enough.
- **Compatibility column.** `GameListModel::Column` gains `COLUMN_COMPAT` after the name, filled by
  `GameListItemCompat` from a hard-coded copy of Satsuma's status list
  (`game_list/satsuma_compat.h`: Playable, In Game +, In Game, Menus, Boots with their colours,
  ranks and tooltips); unknown games leave the cell empty and sort last. Sorting uses the numeric
  rank rather than the display text. `src/tests/qt_common/satsuma_compat.cpp` covers lookup and rank
  order (3 cases, passing).
- **The library's icon precedence is explicit.** `GameListItemPath` now keeps the icon bytes it was
  built with (`IconDataRole`) and clears the cover slug when a cover arrives, so a row can never show
  a stale waiting state; the apply path avoids `dynamic_cast` because the build disables RTTI
  (`-fno-rtti`, `/GR-`).

## [3.2.0] - 2026-11-26

### Changed

- **The game library's Versioned List is gone; Carousel View takes its place.** View > Game List
  Mode now offers Tree View, Grid View and Carousel View, and the carousel is the flat cover mode
  that wraps the whole width, scrolled with the wheel, a drag or the arrow keys
  (`src/veshiru/game/carousel.cpp`, `src/common/settings_enums.h`). A profile saved with the old
  third mode (`game_list_mode=3`) clamps to Carousel View on load, so nobody lands back in Tree
  View. `GameVersionList` and its 92 px rows are deleted.

### Performance

- **GPU thread pinning reaches 4 performance-core hybrid laptops.** `PlanGpuThreadPinning` needed
  six physical performance cores and skipped every 4 P-core + E-core CPU, which is what the Yoshi
  report ran on (`ve3shiru_log.txt`: `GPU thread pinning skipped: 4 physical performance cores,
  needs 6`). The split GPU thread's front and back now take a performance core each from four
  cores up, and the guest cores are pinned to the remaining performance cores only from six, so a
  4 P-core machine keeps one core for the guest pool and the OS instead of giving the two
  latency-critical GPU threads no dedicated core at all
  (`src/common/core_pinning.cpp`, `src/common/thread.cpp`).
- **The all-zero guest page trim can no longer stall a running game for seconds.**
  `HostMemory::TrimZeroPages` took a whole pass — the Yoshi log shows one trimming 11 GiB of
  15.8 GiB resident in 5,738 ms while the game presented, with 2.6 s frames and three frames over
  a second in the same window. A pass over a presenting guest is now bounded to 512 MiB of
  resident pages per slice (`HostMemory::ZeroTrimResult{truncated}`), and because trimmed pages
  leave the working set the next slice continues past them without a cursor. Slices run back to
  back while host commit is tight and stop as soon as the guest pauses, which still gets the full
  pass. Idle and loading sessions keep the full pass, and the "ample host RAM" cut-off drops from
  24 GiB to 20 GiB so a 24 GiB laptop (23.7 GiB reported) is no longer treated as tight
  (`src/common/host_memory.cpp`, `src/core/device_memory.cpp`).
- **Native compute storage binding diagnostics leave the hot path.** Every native compute storage
  binding counted its own bound with a `steady_clock::now()` and three relaxed atomics, always on:
  the Yoshi log binds 371,040 of them in a 10 s window. The counters now need
  `EDEN_NX2_BINDING_STATS=1`; the line itself is unchanged
  (`src/video_core/buffer_cache/buffer_cache.h`, `AGENTS.md`).

### Fixed

- **Search in the carousel view filters the carousel.** `GameList::OnTextChanged` sent the filter
  to the grid in every flat mode, and row-hidden state belongs to the view, so the carousel kept
  showing every game (`src/veshiru/game/game_list.cpp`).
- **The carousel scrolls with the mouse wheel, and its scrollbar stays hidden.** The cover row now
  turns wheel and touchpad deltas into horizontal movement, the way the grid already handled a
  scroll, instead of dropping them because its vertical scrollbar is off
  (`src/veshiru/game/carousel.cpp`).

## [3.1.0] - 2026-11-24

### Changed

- **Defaults: `GraphicsPath::Emulated` (`SPLIT=2`), `VSyncMode::Mailbox`, `use_video_framerate`,
  and `mkw_dynamic_fps`.** On the 4 GB GTX 1650 reference machine (`v22eshiru_log.txt`), running
  Mario Kart World on `VTX-HLE` (`graphics_path=1`) allocated 2.57 GiB of `DeviceLocal` memory
  and 1.24 GiB of `HostVisible` staging with no eviction path on the VTX-HLE image pool, spilling
  into shared PCIe RAM and capping race gameplay at 29.7 FPS (`gpu=31.9 ms`, `cmd_submit=14.2 ms`),
  while `VSyncMode::Fifo` (`vsync_mode=2`) quantized sub-60 Hz frames down to 30 Hz. Defaulting
  `graphics_path` to `GraphicsPath::Emulated` routes Switch 2 rendering through the `SPLIT=2`
  two-thread Maxwell/Ampere path and `TextureCache`'s 4 GB VRAM garbage collector and sparse ASTC
  mip trimming (`satsuma_log.txt`: 53–61 FPS in the same race on the same GTX 1650). Defaulting
  `vsync_mode` to `VSyncMode::Mailbox`, `use_video_framerate` to `true`, and `mkw_dynamic_fps` to
  `true` removes the 30 Hz VSync step-down, paces `Nx2PresentPacer` to `nvnWindowSetPresentInterval`
  during 30 FPS menus/cutscenes, and keeps Mario Kart World's dynamic frame-delta scaling active
  without slowing simulation when a frame misses 16.67 ms (`src/common/settings.h`,
  `src/common/recommended_settings.h`, `src/frontend_common/config.cpp`).
- **Mario Kart World dynamic FPS patch reaches `GraphicsPath::Emulated`.** `PatchMarioKartWorld30Fps`
  in `src/core/loader/nso.cpp` previously gated `mkw_dynamic_fps` behind `nvn_bridge_enabled`,
  leaving the dynamic delta-time patch inert on `GraphicsPath::Emulated`. It now activates whenever
  `!mkw_30 && mkw_dynamic_fps` on Mario Kart World (`0400C3F00006E000`).

### Performance

- **Native 64 KiB uniform bank page-diff tracker and streamed-uniform fast-out.** Switch 2 titles
  bind 64 KiB constant buffer banks (`(*uniform_buffer_sizes)[stage][index] == 0x10000`) tens of
  thousands of times per frame. Previously, `BindHostGraphicsUniformBuffer` ran the bank scan
  before `use_fast_buffer` (uploading 64 KiB even when the draw streamed a 256 B slice) and
  re-marked the entire bank CPU-dirty every frame. `BindHostGraphicsUniformBuffer` now exits
  through `use_fast_buffer` first, and `CheckNativeBankPagesTracked` maintains per-page 4 KiB
  snapshots (`native_bank_pages`, invalidated on `DeleteBuffer`), comparing guest memory via
  inline SSE2 `Nx2BytesEqual` (`src/video_core/buffer_cache/nx2_bytes_equal.h`) only when
  lock-free write filters (`g_collected_write_pages`, `g_buffer_write_pages`), `memory_tracker`,
  a 16-frame hot window, or the once-per-frame safety check ask for it, then coalescing changed
  slices into a single staged `CopyBuffer` (`FlushNativeBankUploads`).
- **Lock-free Switch 2 CPU write collection in `Memory::WriteToRasterizer`.** When `g_nx2_ampere`
  is active and `Nx2MayBeGpuWritten` is clear, `WriteToRasterizer` now collects page writes
  lock-free (`collect_unasked = true`) and marks `g_collected_write_pages` without taking the
  buffer-cache mutex (`src/core/memory.cpp`, `src/video_core/page_filter.h`).
- **`nx2:gsv` present and video decoder sessions run on dedicated `ServerManager` threads.**
  `OpenViSession` (`Nx2Present`) and `OpenVideoSession` (`Nx2Video` / `INx2VideoDecoderService`)
  now spin up isolated guest-core `ServerManager` threads via `RunOnGuestCoreProcess`, preventing
  `WaitSystemEvent` presentation waits and `AppendFrame` NVDEC decode bursts from head-of-line
  blocking `nx2:gsv` IPC on the main service manager (`src/core/hle/service/nx2_gsv.h`).
- **BufferCache overlap chain cutting (`>= 128 MiB`), dead-join-copy skip, and per-frame LRU
  touch guard.** `ResolveOverlaps` now cuts pre-existing buffers `>= 128 MiB` (created in an
  earlier frame) when the shared edge overlap is at most one `CACHING_PAGESIZE` (64 KiB),
  downloading any GPU-modified ranges before deleting the oversized neighbor instead of merging
  adjacent heap blocks into multi-hundred-MiB allocations; same-frame creations tracked in
  `frame_created_buffers` still join normally. `JoinOverlap` skips buffer-to-buffer `CopyBuffer`
  calls (`JoinCopyIsDead` via `WordManager::IsRegionCpuModifiedOnly` /
  `MemoryTrackerBase::IsRegionWhollyCpuModified`) when an overlapped buffer is wholly
  CPU-modified with no GPU-written or pending-download ranges, emitting `PostCopyBarrier()` if all
  copies were skipped. `TouchBuffer` records `lru_touched_tick` on `BufferBase` to skip redundant
  LRU touches within the same `frame_tick`.
- **GPU virtual-to-physical range cache and Mario Kart World pending-work yield.**
  `MemoryManager::MaxContinuousRange` caches single-page contiguous-tail lookups in a 4,096-entry
  `thread_local` table invalidated by `MapSerial()`, and `GPUThread::RunThread` yields rather than
  tight-spinning while Mario Kart World waits on pending command-queue work
  (`src/video_core/memory_manager.cpp`, `src/video_core/gpu_thread.cpp`).

### Fixed

- **Switch 2 per-title compute SSBO sizing and legacy Ampere timestamps.** Mario Kart World
  (`0400C3F00006E000`) and Nintendo Switch Sports (`04008E001F098000`) pass sized NVN
  `{address, size}` compute SSBO descriptors in constant buffers; `BindComputeStorageBuffer` now
  sets `native_pointer = false` for both titles so small bindings are not inflated to 8 MiB and
  written bindings larger than 8 MiB are not truncated (fixing black character/stage models in
  Switch Sports). `StorageBufferBinding` now reads the trailing size word and honors
  `packed_size > 8 MiB` on written native compute descriptors for Kirby Air Riders
  (`0400F9C0231B8000`), and `UsesLegacyAmpereTimestamps` includes `SwitchSportsProgramId`
  (`src/common/game_presets.h`, `src/video_core/gpu_timestamp.h`,
  `src/video_core/buffer_cache/buffer_cache.h`).
- **Tests:** unit coverage added and verified across `src/tests/common/{recommended_settings,first_run_config,game_presets}.cpp`,
  `src/tests/nvn/bridge.cpp`, and `src/tests/video_core/{page_filter,gpu_timestamp,buffer_cache_ports}.cpp`.

## [3.0.0] - 2026-11-24

### Fixed

- **VTX-HLE: descriptor tables in virtual memory pools resolve (the 2.9 reconciler's gap).**
  2.9's `PoolReconciler` read the pool entry at `memory->address + pool->offset + id * 0x20`.
  Mario Kart World keeps its texture pools in *virtual* memory pools (`nvnMemoryPoolMapVirtual`
  on `0x7d00…`), whose GPU addresses are synthetic (`VIRTUAL_POOL_BASE`): nothing the CPU can
  read, so every ask failed before it looked at a texture. The 2.9 log shows it:
  `pool_table_reconciled 0`, `pool_table_unresolved 151860` (14.6 a frame) and 161464 draws of
  the transparent dummy (`descriptor fallback (graphics): texture handle names no texture`, 15.5
  a frame). `Recorder` now keeps every virtual pool's `MapVirtual` mappings (`virtual_mappings`,
  dropped at finalize) and reads the entry through the physical pool the mapping names
  (`ResolveTextureId`); the storage the entry names resolves as before (MKW's textures in virtual
  pools are indexed at their synthetic addresses, which is also what the game wrote into the
  header). Each miss is now counted by reason (`pool_table_unreadable`, `pool_table_empty`,
  `pool_table_no_texture`, `pool_table_size_mismatch`; recorder rows of the unsupported report)
  and the first 8 of a boot log the entry they read (`[nvn] pool table id …: address WxHxD format
  …: <why>`), so a remaining gap on hardware names itself. Tests: "a guest-written descriptor
  table resolves by address", "a descriptor table in a virtual pool resolves through its mapping"
  (`src/tests/nvn/recorder.cpp`). Verified at code level; the MKW menus (character select) are the
  hardware check: `pool_table_reconciled` must climb and the fallback row must fall.

### Added

- **VTX-HLE: compute lookahead — a dispatch no longer compiles its pipeline on the replay
  thread.** A dispatch never skips while its pipeline compiles (a skipped dispatch leaves what
  it writes stale for every later draw), so `GetCompute` was called synchronously and every new
  compute program was translated and compiled on the replay thread at its first dispatch.
  Ocarina of Time's home menu met eleven of them on the reference machine between t=199.7 s and
  t=215.5 s: 28, 1257, 651, 244, 4289, 2297, 1030, 4388, 136, 863, 284 ms — 15.5 s of compile
  for a frame that took 15.9 s (`frame 80580 us (max 15898674)`); the heartbeat's `eventcpu 1481
  calls / 16494 ms` is the same time, so the dispatches ran from streams a CPU event released.
  With asynchronous shaders on
  (`PipelineCacheOptions::prefetch_compute`), the replay now scans the records ahead at the start
  of every list (`DrawContext::PrefetchUpcomingCompute`: op words only first, which costs
  nanoseconds when no dispatch is in the window; then a pass that applies the binding commands
  with the replay's own `Handle`, state restored) and for each dispatch to come calls
  `PipelineCache::PrefetchCompute`: the key as `GetCompute` builds it, a hit or a pending key
  returns, otherwise the oracle is frozen with the program's control tables and the compile is
  queued on the workers (up to 16 in flight: the dispatches of a submitted list all run, so
  their compiles are needed work, not guesses). The dispatch's own lookup then
  finds the pipeline or waits for the job that much less; a pipeline whose recorded queries the
  dispatch's oracle does not confirm is compiled again there, exactly as before, and a failed
  speculative compile is not made permanent. Lines: `[nvn] compute lookahead: N compiles queued,
  M pipelines used`, compiles logged as `compute prefetch`, `first dispatch N ms` now shows the
  remaining wait. Tests: "Compute lookahead: the dispatch finds the pipeline the workers built",
  "Compute lookahead off: nothing is queued" (`src/tests/nvn/pipeline_cache.cpp`). Verified at
  code level; the OOT home menu first entry (cold cache) is the hardware check.
- **Heartbeat: `cmd(n/ms/ms_per_present)`.** The replay's per-command times now also show the
  milliseconds per present, the number the 2.9 MKW log had to be divided by hand (`submit
  52677/398104` is 38 ms a present).
- **`EDEN_NX2_NVN_MKW_DRIVER_CACHE=1`** keeps the NVIDIA driver pipeline cache for Mario Kart
  World for one session (the renderer otherwise starts MKW with an empty one to isolate the
  warm-start rendering regression; the NVN pipeline records are preloaded either way). An A/B
  switch for the hardware validation, documented in `AGENTS.md`.

- **VTX-HLE: a wider graphics lookahead for Mario Kart World.** `PrefetchUpcomingGraphics`
  (MKW only, `prefetch_graphics`) scanned 192 commands / 8 draws ahead of a `GetGraphics` miss
  and stopped at every command outside its whitelist. The 2.9 MKW log: 186 of 716 run-time
  compiles came through the lookahead and every one was used, while 502 GPL fast links (p50
  129 ms on the GTX 1650: a new shader set compiles its library parts) ran on the replay thread
  — MKW's draws are never skipped (`may_skip` excludes it), so each was a stall. 3.0 widens the
  window to 512 commands / 16 draws, tracks the texture/sampler pool bases through the scan (a
  handle word of a uniform buffer resolves through them), and passes the commands that touch
  nothing a pipeline key reads (copies, clears, syncs, reports, inline uniform updates); a wrong
  guess past those is rejected by the draw's `QueriesMatch` and compiled again there, never
  used. Speculative on the log's numbers; the hardware check is `graphics lookahead: N compiles
  queued` against the `pipeline compile time` line of the same run.

### Investigated

- **The 2.9 Mario Kart World log (v2.9.0, 10317 presents in 1309 s).** No pipeline stalls:
  `NoteWait` ≤ 102 ms, 0 draws skipped awaiting a pipeline, 529 slow compiles over 82.5 s of
  which 502 are fast links. The replay thread's time is in `submit` (398 s of the 1309 s, 38 ms
  a present, ~32 µs a draw for 12.45 M draws): CPU-side replay work, not compiles. Pass breaks
  (894 k, 87 a frame) are 759 k `SetRenderTargets`, ~74 real target changes a frame at ~1200
  draws a frame: the game's pass structure, not `memcmp` noise. The device heap reports 7.0 GB
  used against a 3.3 GB budget (4 GB card) with 12.6 GB of storage images in host types
  (`storage_images spilled 12609/15990 MiB`): VRAM oversubscription is the other candidate for
  the 100-140 ms frames of the second half, and `EDEN_NX2_GPU_PROFILE=1` on the reference
  machine is the next step (GPU waits by zone). Not changed in this release: speculative
  renderer changes need that profile first.
- **The 2.9 Ocarina of Time logs.** Compiles are 26 of 16207 ms: 15 graphics fast links (0.7 s)
  and 11 compute (15.5 s), the compute ones synchronous at first dispatch (above). The pool
  import (473 ms) and the present path (0.3 ms a present) are not the cost.

### Changed

- **Version** bumped to 3.0.0; release notes in `docs/release-notes/3.0.0.md`.

## [2.9.0] - 2026-11-23

### Fixed

- **VTX-HLE: UI layers the guest wrote into descriptor pools now resolve.** The SDK's bulk
  descriptor table writes (`nvnTexturePoolWriteDescriptorTableData`, which carries no driver
  function id: the bootstrap loader returns NULL and the SDK's own code runs) left Tegra texture
  headers in pool guest memory and nothing in the recorder's registration table, so every draw
  sampling those ids bound the transparent dummy and whole UI layers vanished (Mario Kart World's
  character select: ~69 ids a frame in the unsupported TSV,
  `descriptor fallback (graphics): texture handle names no texture`). `Recorder` now implements
  `PoolReconciler` (`video_core/nvn/pool_reconcile.h`, published through `Sink::SetPoolReconciler`
  with the guest-memory pointer's lifecycle): when a draw's handle names no texture, the replay
  asks the recorder, which reads the pool entry at `base + id * sizeof(TICEntry)` (and at double
  stride for padded pools) and resolves the storage the header names by guest address against the
  live textures (`textures_by_address`, width/height checked, plain texture over view). A hit
  registers the id in the descriptor table so later submissions carry it; counters
  `pool_table_reconciled` / `pool_table_unresolved` join the recorder rows of the unsupported TSV.
  See the NVN `DESIGN.md`, "Guest-written descriptor tables".

### Added

- **Simpler per-game properties (2.9 UI overhaul).** The per-game dialog now opens with a plain
  words banner ("changes here override your global configuration for this game only…"), every
  tab carries a one-line tooltip saying what it holds, and a new **Reset to Global** button puts
  every override for the game back on its global value in one confirmed click (driving each
  widget's own restore path; Add-Ons and input profiles untouched). The banner is styled by the
  Veshiru theme (`QLabel#PerGameBanner`).

### Changed

- **Optimized defaults for everyone (2.9).** New global defaults, the first-run profile
  (`frontend_common/config.cpp`) and the recommended-settings table
  (`common/recommended_settings.h`) now agree on the set the 2.7/2.8 measurements on the
  i7-10750H + GTX 1650 4 GB reference machine came from: `graphics_path` = VTX-HLE (NVN) for
  Switch 2 titles, `use_asynchronous_shaders`, `async_presentation`, `nvn_pipeline_library` and
  `build_all_cached_shaders` on, `native_async_draws` = Bounded, `renderer_force_max_clock` on
  (a downclock between frames is a hitch), `precache_shaders` = Ask so the load screen builds the
  driver cache once. Existing configs keep their values; `Use recommended settings` and brand-new
  profiles pick the new set up.
- **Version** bumped to 2.9.0; release notes in `docs/release-notes/2.9.0.md`.

### Investigated

- **Veshiru 1.3's Mario Kart World work, re-checked for 2.9.** 1.3 brought the R16G16B16A16_SFLOAT
  HDR swapchain preservation for MKW and the Eglantine MKW fixes (`#870` legacy GPU timestamps,
  `#871` lighting sparse atlas) into the emulated path; 2.9 verifies the VTX-HLE path keeps their
  equivalents (HDR present tone-mapping, sparse/tiled storages) and that the MKW stability knobs
  (`mkw_30fps`, `mkw_dynamic_fps`) stay off in every optimized profile.
- **Eglantine `daily-20261122`, Lichii and Orchid releases** surveyed for 2.9 capability ideas
  (async pipeline translation workers, graphics-server pool sizing, host page-out ordering); the
  NVN replay's own counters guided what landed here.

## [2.8.0] - 2026-11-23

### Added

- **VTX-HLE (NVN) high-level graphics path for Switch 2 titles.** Ported from
  [Eglantine](https://github.com/Djihads80/Eglantine) (`810f44f5` + PR `#948` through `93b06ee7`),
  bringing VTX-HLE by Vortex727 (`https://github.com/Vortex727/FUKKO`) and FUKKO by Vortex727
  (`https://github.com/Vortex727/FUKKO`), with bridge design informed by `nxnative` by seedds
  (MIT), ShiftX2 fixes by Duck912, and DirectXTex BC7 encoding (MIT):
  - **NVN HLE bridge & command recording** (`src/core/hle/nvn/`, `src/video_core/nvn/`,
    `src/core/memory/page_tracker_state.*`): intercepts Switch 2 NVN2 calls (`functions_*`,
    `hle_runtime`, pools, buffers, textures, samplers, programs, command buffers, queues, syncs,
    events, windows, native image, and DLSS thunks), records command buffers into compact record
    streams, and tracks guest CPU writes / lazy GPU write-back pages only while VTX-HLE is active.
  - **Vulkan NVN replay & shader cache** (`src/video_core/renderer_vulkan/nvn/`,
    `src/video_core/host_shaders/nvn_*.comp`, `src/video_core/shader_log.*`): replays recorded
    NVN command lists on Vulkan with Ampere shader lowering, raw global memory access via buffer
    device addresses, smart BC stand-ins for ASTC textures (`bc_encoder.comp`, `bc7_encoder.comp`,
    `nvn_bc_copy.comp`), disk pipeline cache v18 (`nvn_pipelines.*.bin` and `nvn_pipelines.vkcache`)
    with automatic transition cleanup (`ClearShaderCachesForNvn`), and periodic shader refresh mode.
  - **Per-game & global Graphics Path settings** (`src/common/settings*`,
    `src/common/vtx_hle_settings.*`, `src/veshiru/configuration/vtx_hle_grey.*`,
    `configure_graphics.*`, `configure_per_game.cpp`): adds **Graphics → Graphics path**
    (`Emulated GPU` default, `VTX-HLE (NVN)` opt-in, plus `EDEN_NX2_NVN_HLE=1/0`), VTX-HLE toggles
    (`nvn_in_pass_queries`, `nvn_pipeline_library`, `nvn_sync_diet`, `nvn_shader_refresh`,
    `nvn_smart_bc`), and greys out Emulated-GPU-only controls while VTX-HLE is selected.
  - **NVN unit tests & notices** (`src/tests/nvn/`, `vtx-hle/NOTICE`,
    `third_party_notices/VTX-HLE.txt`).
- **Pre-NVN stability & Veshiru parity fixes.** Preserved Veshiru's existing features alongside the
  port (`EGLANTINE_STREAMLINE` / NVIDIA DLSS, FSR3/FSR4, `mesh_as_compute`, `Nx2FastDraw`,
  `DownloadLanding`, `Nx2Spikes`, `VulkanPipelineCacheVersion = 54`, Ocarina of Time stability
  profile, zero-page trim deferral, atomic game-list refresh, `union Result`, and `IsBlockLinearSizeCompatible`).

## [2.7.0] - 2026-11-22

### Added

- **Ocarina of Time runs a per-title stability profile on cards that cannot build pipelines
  mid-scene.** The 2026-11-22 logs from the reference machine (i7-10750H, GTX 1650 4 GB, 32 GiB)
  show three things happening in the same first visit to a busy area: 56 pipelines built on demand
  in one 10 s window with 5.8 s of draws held for them and single frames of 0.1-18.6 s; compute
  dispatches skipped for the frame because their pipeline was still building (a per-frame billboard
  drawn where it was the previous frame, which is what the fairy's up-and-down flicker is); and
  30-353 CPU reads of GPU-written memory per 10 s at 5-7 ms average, 60-140 ms worst. `Core::
  GameSettings` now names the title (`WantsStabilityProfile`) and, where the user's own
  configuration does not already provide each part, builds the whole recorded pipeline cache while
  the game loads and keeps it built (`Settings::BuildAllCachedShaders`, fed by a new session flag so
  nothing is written to disk), forces reactive flushing, and keeps the GPU engines' inner writes
  invalidating the CPU view. `EDEN_NX2_OOT_PROFILE=0` turns the whole profile off for one session so
  the same machine can A/B it, and one log line names what was turned on. `[verified: unit tests for
  the title list and every combination of the profile rule, including the session switch; the
  three-log analysis in docs/performance/2.7-oot-i7-10750h-gtx1650.md comes from the attached
  logs; unverified: that the flicker and the freezes are gone on hardware]`
- **Images that go over the memory budget are counted instead of truncated.** The allocator logged
  the first 32 over-budget image allocations per process and then stopped; all three 2026-11-22
  Ocarina logs stop at exactly 32, so none of them says how many images really went over, and the
  same five shapes filled every line. It now logs one warning per distinct shape (up to 64) and a
  running total with the shape count every 256 allocations. `[verified: the shape key packs width,
  height, depth, mip levels, layers and format without overlapping bits, and the cap keeps the
  logging bounded; unverified: the effect on a capture, which needs a session on hardware]`
- **The `nx2:vi2 last 600 presents` line counts the freezes separately from the slow frames.** A
  window of 600 presents read `10 fps` in three of the 2026-11-22 logs while 95% of its frames were
  16.7 ms, because 30 of them were over 100 ms and three of those lasted 1.2-18.6 s. The average is
  not a frame rate when a handful of frames last seconds, so the line now reports `N over 1 s`
  beside `N over 100 ms`. `[verified: the counts are taken from the same per-frame interval the
  existing over-100 ms count uses; the logs it was built from contain 486 ms-18.6 s frames;
  unverified: nothing, the format change is additive]`

### Changed

- **The all-zero guest page trim no longer runs while the game is presenting a frame.** A pass
  reads the whole resident guest working set under VAD locks: the 2026-11-22 logs have it taking
  1700 ms and 2149 ms in the middle of Ocarina's gameplay, which the player sees as a freeze. The
  saving is optional, so `Core::ShouldTrimZeroPages` now holds the pass back while the guest is
  presenting and lets it run when the game pauses, loads or sits in a menu; under real host memory
  pressure it still runs, once per escape interval instead of every 5-30 s (120 s on a 32 GiB host,
  20 s on a 16 GiB one). One log line explains the first deferral. `[verified: unit tests over the
  whole truth table of the predicate; unverified: the effect on a session on hardware]`
- **Release pages carry short, user-facing notes.** `tools/ci/release-description.sh <version>`
  prints `docs/release-notes/<version>.md` when it exists and the CHANGELOG section otherwise
  (release candidates use the notes of the release they are a candidate for); the release workflow
  and `release-notes.sh` both take it from there, and the Windows-only note, the download table and
  a link to `CHANGELOG.md` follow. The 2.7.0 notes describe the Ocarina of Time changes in the terms
  a player uses (freezes, flicker, second-long pauses), say what the release costs (a longer first
  load) and what to do if something still stutters, in a "What's better" / "Good to know" shape
  rather than a list of defects. `docs/release-notes/README.md` says how to write them.
  `[verified: the script and the workflow's notes assembly were run for 2.7.0 and for a version
  without notes (2.6.0); unverified: the rendered release page, which only a publish run produces]`
- **Ocarina of Time on the reference machine: analysis and settings** in
  `docs/performance/2.7-oot-i7-10750h-gtx1650.md`, covering all three 2026-11-22 logs (frame-gen
  off, frame-gen on, and FPS Unlock off), what the freezes and the flicker come from, what 2.7
  changes and what it deliberately does not, and where the release stands against Fritchii's
  4-8 GB fixes (the retention it describes is 2.5/2.6 work of this tree's own; nothing here is
  ported from it, and the one credited port is the skipped empty flush from an earlier round).

## [2.6.0] - 2026-11-22

### Changed

- **Star Fox (Switch 2) and Donkey Kong Bananza run with the guest clock at Normal for the session
  when "CPU Clock" is inherited from the global profile as Boost.** `Core::Timing::GetClockTicks`
  derives the guest tick counter from the host wall clock in multicore and multiplies it by
  1734/1020 for Boost, while kernel sleeps and GPU timestamps stay at wall time, so those two
  titles saw guest time run 1.7x fast: a 60 Hz scene presented about 39 times a second, and Bananza
  measured its own CPU frames over budget and fell back to swap interval 2 (30 FPS) with vblank
  headroom left. `Core::GameSettings` now names the titles that pace themselves by that clock
  (`NeedsGuestClockPacing`) and holds their clock at Normal when the inherited clock is Boost
  (`HoldsClockAtNormal`); a clock chosen for the game itself, Overclock included, is left alone and
  nothing on disk is rewritten. Adapted from Orchid 0.12.0's "keep Normal CPU clock for Donkey Kong
  Bananza and Star Fox" (MythosOfs/Orchid PR #180, Eglantine lineage), which measured Star Fox
  39.19 → 58.22 FPS and Bananza 57.75 → 59.74 mean FPS with its 30-FPS drops going 16 → 0 on an
  RX 9070 XT. `[verified: unit tests for the title list and every combination of the hold rule;
  unverified: frame rates on the target machine]`
- **`Common::RangeMap`'s `Map`/`Unmap` walk the tree twice instead of four times.** The map behind
  `Tegra::MemoryManager`'s PTE-kind tracking found the two surrounding values with its own
  `lower_bound`/`upper_bound` and then searched again for the erase range. It now keeps the two
  iterators it already has, erases the range between them and inserts with a hint. Adapted from
  Orchid `f4edd9c8` / Eglantine `c6dd1d0214` (goof787lord), with Orchid's randomized flat-model
  test. `[verified: standalone host benchmark (g++ 12.2.0, -O2), 3,000,000 random Map calls, three
  runs each: 2.5's header 1.014-1.068 s (median 342 ns per Map), 2.6's 0.637-0.681 s (median
  214 ns per Map, 37% less), identical final-state digest in both builds; a 40-seed x 2000-operation
  randomized check against a flat model passes for both headers; unverified: the effect inside a
  game]`
- **Deep Current is a step brighter and bluer.** Every token moved: app background `#07111F` →
  `#0A1526`, surface `#0B1B2D` → `#0E2140`, elevated `#10253B` → `#14304F`, border `#1D3B58` →
  `#274C74`, primary blue `#258BFF` → `#3D9BFF`, bright blue `#3BA7FF` → `#5FBEFF`, cyan
  `#42D9F5` → `#5FE1FA`, with hover/pressed/selection, the text ramp and faint lifted to match
  (`dist/qt_themes/veshiru/style.qss`, `VeshiruPalette()`, both link colours, and the token sheet
  that is the record). Filled accent surfaces — the selected menu row, the default button in all
  three states and the item-view highlight — take dark navy text (`#06121F`) because white on
  `#3D9BFF` is only 2.9:1; contrast computed from the committed colours: text 16.75:1, muted
  5.30:1, faint 5.50:1 (3.68:1 in 2.5), accent 6.38:1 on the window, selected-row 6.58:1. The
  HOME-applet news artwork was regenerated with the same gradient. `[verified: contrast ratios
  computed from the exact hex values and the stylesheet's compositing; unverified: how it looks on
  a real panel]`
- **The interface applies its theme stylesheet once.** `MainWindow::UpdateUITheme` read the theme
  file through a `QTextStream` twice; the second `readAll()` returns nothing, and that empty result
  was set as the *window's* stylesheet, making Qt re-resolve the style of every child for no visual
  change. The sheet is now read once and set on the application only. `[verified: the call path and
  Qt's handling of an empty widget stylesheet; unverified: measured restyle time on Windows]`

### Added

- **`docs/performance/2.6-performance-and-ui.md`** records the measurement, the palette token
  table, the contrast table, what was audited and deliberately not changed (on-demand pipeline
  compilation, vertex-input dynamic state, storage-binding reuse, texture-cache limits) and how to
  check the clock hold on the NH77DB.
- **`docs/2.6-arena-agent-patch.txt`** is a plain-text patch manifest: the exact edits, the
  verification run for each, and the limits of what was proved.
- **A randomized Range Map test** (`src/tests/common/range_map.cpp`) compares 2000 random maps
  against a flat model at every address, and **`src/tests/core/game_settings.cpp`** covers the
  paced-title list and the hold rule.

### Known issues / not addressed in 2.6

- **No FPS number is claimed for this build on the reference machine.** The only measured frame
  rates quoted above are Orchid's, from its own hardware and build. Run the checklist in
  `docs/performance/2.5-operator-checklist.md` for anything stronger.
- **On-demand pipeline compilation still dominates Kakariko's stutter** on the 4 GB GTX 1650
  (`docs/performance/2.5-oot-switch2-gtx1650.md`). 2.6 does not change pipeline scheduling: this
  tree already builds deferred pipelines on worker threads with priority promotion, and the
  reference projects' pipeline ownership work describes what it already does.
- **Boost remains the wrong clock for those two titles**, and the hold applies only when the clock
  is inherited; a per-game Boost is still honoured and still costs the frame rate.

### Verified

- Host `g++ 12.2.0` standalone harnesses for the Range Map change: the 3-run benchmark table above,
  the digest that proves both headers end in the same map, and the 40-seed randomized model check.
- Palette contrast arithmetic from the committed hex values, and the regenerated news JPEGs (15427
  and 4687 bytes) rendered and inspected.
- A source grep that the old palette hexes no longer appear in the theme or the palette code.
- **Windows clang-cl production build and the full test suite, on this release's head:** CI run
  [44984651181](https://github.com/2archiver/Veshiru/actions/runs/44984651181) passed configure,
  `cmake --build build` with `ENABLE_WERROR=ON`, the console-subsystem and import checks, and
  `ctest --test-dir build --output-on-failure --no-tests=error`, which includes the new Range Map
  and game-settings cases.

### Unverified

- Every frame-rate claim for Veshiru itself, and the clock hold in a running game: no title was
  booted for 2.6.
- How the palette looks on a panel, and the restyle saving in a running GUI.

## [2.5.0] - 2026-11-22

### Changed

- **Synchronize Core Speed is on by default.** `Core.sync_core_speed` now defaults to `true` in
  the built-in value, the first-run profile that the configuration seeder writes, and the
  recommended-settings table, so a fresh profile never runs the guest clock ahead of the speed
  limit; the change applies to fresh installs and to "Use recommended settings". Existing
  configurations keep their stored values; nothing on disk is rewritten. The `first-run config`
  test now expects the new default. `[verified: settings/recommended/seed/test all changed
  together; unverified: hardware run — CI is the build gate for this branch]`

### Fixed

- **The HOME Menu news applet loads the Veshiru icon.** The news feed built its `list_image` and
  `main_image` binaries from `eden-emu.dev`-hosted files that Veshiru cannot rely on, so the
  news area rendered without an icon (or with another project's). The bundled default images
  are now embedded JPEGs (800x450 and 320x180, rendered from `dist/branding/veshiru_icon.png`;
  `tools/ci/embed-news-images.py` regenerates `news_images.h`), the per-release image download
  is gone, and the feed works offline. `<news_id>_{small,large}.jpg` files dropped into the
  news images cache directory are still honoured ahead of the bundled artwork. The msgpack
  `topic_id` is `veshiru`, and the topic list the applet queries advertises `veshiru` as well
  (previously `eden`). `[verified: the embedded assets and encoder output were inspected and
  are well-formed JPEGs; unverified: HOME Menu rendering on hardware]`

- **The `veshiru-cmd` loader error message told users to visit "the Eden wiki" and "the Eden
  discord", and the GitHub issue template offered an "Eden Discord" contact link.** Both now
  point at the Veshiru repository and its issue tracker. (The remaining `EDEN_*` environment
  variables and `EdenPath` directory names are the fork's on-disk and IPC-compatible names;
  renaming them is a migration, not a string change. The Discord IPC environment variable names
  stay as-is.) `[verified: grep for user-facing "Eden" strings in the launch path and
  .github comes back clean; the Discord icon URL host and the news topic id are already
  Veshiru]`

### Added

- **Ocarina of Time (Switch 2) performance notes for the GTX 1650.**
  `docs/performance/2.5-oot-switch2-gtx1650.md` reads all five session logs from the 2026-11-22
  testing (title 0400486024DEC000 v2.0.0 on a Metabox NH77DB: i7-10750H, GTX 1650 4 GB,
  31.8 GiB RAM), quantifies the Kakariko walk-through (up to `frame 106381 us`, 212 of 600
  presents over 100 ms, up to 7.8 s of draws held per 10 s window, one 39.4 s frame on first
  entry), and gives the per-game settings that matter on this card (lower the texture cache
  memory limit below 3935, `precache_shaders` Ask/Always, frame generation only above ~30 real
  FPS). It also records what this machine cannot do, so expectations stay honest. No performance
  renderer change ships in 2.5.0. `[verified: every number quoted in the document comes from the
  five attached logs; not verified: a post-change session on hardware]`
- **Pipeline timeline tracing (`EDEN_NX2_PIPELINE_BUILD_TRACE=<file>`) gains three markers.**
  Boot-time pipeline loads now log `SUBMIT` (a record queued to the job scheduler), and each
  deferred SPIR-V emission logs `EMIT-BEG`/`EMIT-END`, so a cold load can be attributed end to end
  with the existing driver `BEGIN`/`END` (vkCreate*Pipelines) lines: queue → emission → driver
  create call → usable. No behaviour change when the variable is unset.
- **Benchmark contract and operator checklist** (`docs/performance/2.5-benchmark-contract.md`,
  `docs/performance/2.5-operator-checklist.md`). The contract defines matched before/after
  captures (≥ 3 per scenario × cache condition, same machine/firmware/title/save/route/settings/
  driver/AC/output, frame-gen off, sync on, separate cache dirs), frame metrics (mean real FPS,
  p50/p99/p99.9 intervals, hitch counts > 100 ms and > 250 ms), and the [2.5.0] Kakariko gate
  (mean ≥ 10 real FPS **and** p99 ≤ 100 ms on the 60 s route). No release claim may be quoted
  without running it.

### Known issues / not addressed in 2.5.0

- **Discord Rich Presence still displays "Eden" as the application name.** The bundled client ID
  is the Eden-lineage community application; Discord renders the registered application name and
  no client-side payload can override it. 2.5.0 keeps it so presence works out of the box, and
  documents the swap to a Veshiru-owned application in `src/qt_common/discord/discord_application.h`
  (create the application at discord.com/developers/applications, replace
  `VESHIRU_DISCORD_APPLICATION_ID`, update the `discord-<id>` cleanup key in
  `dist/installer.nsi`). Everything the client sends is already Veshiru ("Playing <game>",
  "Veshiru <version>", "large_text": "Veshiru", icon from this repo); only the application name
  is not. Users who do not want the mislabelled entry can turn it off under Configure → Web →
  "Show current game in Discord (Rich Presence)".
- **Kakariko stays heavy on a cold shader cache on 4 GB cards.** 2.5.0 ships the analysis and
  the recommended per-game settings, not a renderer fix; see the notes document.
- **The one 39.4 s frame** (Kakariko first entry, 78 pipelines built in 10 s, 21 s of draws
  held) is documented as an investigation, not yet diagnosed end to end.
- **`precache_shaders` stays `Off` in the recommended table** (right for a cold cache and for
  boot time); turning it on per game is a valid choice once the cache is warm.
- **No performance numbers are claimed for 2.5.0.** The renderer paths, the Kakariko real-FPS
  gate and every VRAM figure are documented, but no before/after capture exists yet on the target
  machine; 2.5.0 ships the fixes, the analysis and the measurement tooling. Hardware verification
  belongs to `docs/performance/2.5-operator-checklist.md` and is the release blocker it documents.

## [2.4.1] - 2026-11-21

Ports six self-contained stability and hot-path fixes from Lichii `nx2` `3165970a`, with the
upstream commit named in each file. No frame-generation behaviour changed.

### Fixed

- **`UniqueFunction` owns a callable given as an lvalue.** It previously stored `Functor` with a
  forwarding reference, so a callable passed by name as `const` was kept as a reference;
  `QueueVulkanPipelineCacheSave` queues `const auto save = ...`, and the serialization worker ran
  that lambda after its stack frame returned. It now stores `std::decay_t<Functor>`, constrains
  construction and calls through `std::invoke`. Ported from Lichii `249d889b`.
  `[verified: host g++ harness covers const/non-const lvalues, std::ref, member pointers and the
  construction constraints; unverified: the original crash on hardware]`
- **Shader `TrackAddend` no longer recurses without a depth limit.** A long `IAdd32` chain could
  overflow the host stack while translating a shader; it now uses an explicit stack with the same
  visit order. Ported from Lichii `19dcffea`.
  `[verified: same visit order and ambiguity rule by inspection; unverified: a title with the long
  chain]`
- **A failed `ScratchBuffer::resize_destructive` leaves a consistent buffer.** The old order
  raised the capacity before allocating, so a failed growth left a capacity with no storage. It
  now releases first; a failure leaves an empty, reusable buffer. Ported from Lichii `64ea088a`
  (the ScratchBuffer part only). `[verified: host g++ failure-injection harness and a new ctest
  case; unverified: memory pressure in a game]`
- **Sparse texture segments with no device translation are skipped, not asserted.** A segment can
  lose its translation between the submapped-range query and the lookup. The first eight are
  logged, the rest are skipped, and iteration continues. Ported from Lichii `4a558454` (originally
  Eglantine `19dfa543`). `[unverified: a title that hits the race]`
- **Unmapped guest writes no longer flood the log.** `Write`, `WriteExclusive` and
  `WriteExclusive128` now log the first 1000 and then one per 100000, as unmapped reads already
  did. A guest spinning on a bad pointer could otherwise write a ~100 MB log and slow the run.
  Ported from Lichii `528dae4b`. `[verified: code path by inspection; unverified: the pathological
  guest]`

### Changed

- **The GPU snapshot copier parks its waiter.** After 4096 spins, `WaitFor` now waits on the
  completion atomic and the copier notifies after each job, instead of yielding in a loop. Ported
  from Lichii `4a3dbf64`. `[unverified: frame-time effect on the GTX 1650]`

### Verified

- Windows clang-cl production build and ctest: CI run
  [44892557878](https://github.com/2archiver/Veshiru/actions/runs/44892557878) passed configure,
  `cmake --build build` with `ENABLE_WERROR=ON`, both executable checks and
  `ctest --test-dir build --output-on-failure --no-tests=error` on commit `5838714`.
- Host `g++ -std=c++20` harnesses for `UniqueFunction` (const/non-const lvalues, `std::ref`,
  member pointers, construction constraints) and `ScratchBuffer` (failure injection and reuse).

### Not ported

- Lichii's 4 MiB device-buffer blocks: Veshiru already uses 8 MiB; the extra step is unmeasured.
- Spill-collect GC change: Veshiru has no host-spill collect path.
- Texel-buffer clamp, GPU-split parking and GPFIFO inline headers: deferred; reasons and exact
  commits are in [the comparison](docs/2.4-lichii-comparison.md).

## [2.4.0] - 2026-11-21

Versioned List, Discord Rich Presence, crash dumps, the HOME Menu news applet, notification icons
and the About wordmark. The Windows clang-cl production build and ctest passed on CI (run
44887537553, commit 4dc37f0, `-DENABLE_WERROR=ON`). GUI rendering and live Discord/crash behaviour
still need a desktop run, so those entries are marked unverified.

### Added

- **Versioned List rebuilt from the active theme palette.** The 2.3 view painted its rows from
  `QPalette::Base`, the near-black `#07111F` app background, which read as a black panel inside
  the dark blue window. The new delegate takes every colour from `QPalette` (row surface
  `QPalette::Mid` = `#132D46` on Deep Current), enforces WCAG AA at paint time, and adds a version
  pill, dimmed title ID, file size, play time, hover/selected accent bar and a marked `Missing`
  row that keeps the old path in its model tooltip. No raw background or text hex value remains in
  the mode. `[verified: contrast computed from the shipped palette — title 12.66:1, secondary
  7.68:1, badge 5.37:1 after the runtime adjustment, selected title 8.95:1, row surface 1.34:1
  against the window; unverified: rendering in a running GUI]`
- **Discord Rich Presence ships its own application ID.** The user-facing Application ID field is
  gone; presence is on by default behind one checkbox in Configure → Web. The build handshakes
  with the constant in `src/qt_common/discord/discord_application.h`, sends "Playing <game>",
  the resolved game version, elapsed time and the Veshiru icon, and stays at Debug when Discord
  is missing. `[verified: payload built and asserted by a host g++ harness, including the assets
  object, escaping and the digits-only ID; unverified: live Discord on a desktop]`
- **Notification-area icon and toasts use the embedded Veshiru icon.** A tray icon is created from
  `:/img/veshiru.ico` (never a relative path), the application window icon is set at startup, and
  update-available, install-finished, profile-import-finished, game-started (only while the
  window is inactive) and Qt critical-error toasts all pass that icon explicitly. `[unverified: tray/toast appearance on a
  real desktop]`

### Changed

- **Crash dumps removed.** `eden_crash.dmp`, the Breakpad integration and the `crash_dumps`
  directory are gone; the Windows handler still logs the exception code, faulting module+offset,
  thread name and stack as one Critical line, written and flushed directly by
  `TryWriteCrash`. Ordinary logging and the sanitised Export diagnostics zip are unchanged.
  `[verified: no source, CMake or installer reference to eden_crash/breakpad/CrashDumpsDir remains; the crash line
  path is unchanged and flushes per line; unverified: forced crash on Windows]`
- **HOME Menu news applet opens GitHub.** "Open Forgejo" → "Open GitHub", "View more on GitHub",
  the link allow-list now accepts `github.com`, the news author/topic is Veshiru, and the update
  dialog plus the remaining user-facing Eden-Forgejo links point at
  `https://github.com/2archiver/Veshiru`. `.forgejo` CI is untouched.
  `[unverified: the in-emulator news applet]`
- **No performance or frame-generation code changed in 2.4.** Source comparison against Lichii
  `nx2` `b198feb` shows the reduced-resolution flow pass, hitch skip, pacer and VRAM cap already
  present and more developed than Lichii's. Without a GPU to measure on, changing them would be a
  guess. See [the 2.4 comparison](docs/2.4-lichii-comparison.md). `[source-level only]`

### Fixed

- **The About dialog showed the Lichii wordmark.** `dist/veshiru_wordmark.png` and its 2x variant
  were the upstream project's artwork; both are regenerated as a Veshiru wordmark in the Deep
  Current accent colours. `[verified: asset inspected at 1x and 2x on dark and light backgrounds;
  unverified: the dialog in a running GUI]`

### Verified

- Windows clang-cl production build and tests: CI run
  [44887537553](https://github.com/2archiver/Veshiru/actions/runs/44887537553) passed configure,
  `cmake --build build` with `ENABLE_WERROR=ON`, the console-subsystem and import checks, and
  `ctest --test-dir build --output-on-failure --no-tests=error`. The exact configure line is in
  `.github/workflows/build-check.yml`.
- Discord payload/application-ID logic: standalone host `g++ -std=c++20` build of
  `discord_payload.cpp` with all assertions passing (`ALL CHECKS PASSED (0)`).
- Contrast values above, computed from the exact `VeshiruPalette()` colours and the delegate's
  compositing/adjustment rules.
- A source/CMake grep for `eden_crash`, `breakpad`, `CrashDumpsDir` and
  `VESHIRU_CRASH_DUMPS` finds no hits outside this changelog.
- The regenerated wordmark rendered on `#07111F` and `#F3F6FA` and inspected.

### Unverified

- GUI rendering of the Versioned List, the tray icon/toasts and the About dialog: CI proves it
  compiles and the tests pass, not how it looks.
- Live Discord presence with the client open and closed.
- A forced host crash on Windows writing no `.dmp` while still flushing the log line.
- The HOME Menu news applet's new button and link.

## [2.3.0] - 2026-11-21

Every entry carries a tag. `[verified: <how>]` means it was run, or a CI job proved it; a green
CI means the code builds and the tests pass, not that a game or Discord behaves. `[unverified]`
means nobody has observed it. The Verified and Unverified sections below summarize.

### Fixed

- **The Windows production build, broken on main since the 2.3 library merge.** `game_list.cpp`
  called `isRowHidden` (removed with the view change) and used `Veshiru` without its include;
  both compile errors are repaired, and CI compiles the Discord RPC TU (`USE_DISCORD_PRESENCE=ON`)
  so a broken include cannot ship silently again. `[verified: Windows clang-cl build in CI]`

### Added

- **Discord Rich Presence over a local IPC client (Windows).** Presence is opt-in, uses a
  user-supplied Discord Application ID (none is bundled), and only sends the game title, version
  and elapsed-time timestamp plus the required local IPC metadata. The worker owns one persistent
  pipe connection with overlapped I/O, a 15-second send rate limit, and reconnect backoff of 1 to
  60 seconds with a bounded shutdown. Artwork lookups and the third-party RPC library were
  removed. The activity name is derived from the build version, and the payload escaping is
  covered by unit tests. `[verified: payload/version unit tests; unverified: live Discord behavior
  on a real desktop]`
- **Versioned List game-library mode.** A new compact, keyboard/controller-friendly card list shows
  cover art, title, content type, play time and the installed game version at a glance. The
  version comes from one shared resolver (`GameListVersion::Resolve`: enabled update > control
  metadata > display version > "1.0.0" only when a base NACP exists); an unknown version hides
  the badge, and Discord reports the same version. `[verified: resolver unit tests; unverified:
  badge rendering in a running GUI]`

### Changed

- **Vulkan storage-binding cache reads only stable GPU mapping generations.** Cache hits are
  bypassed while a page-table update is in progress, so a service thread cannot reuse a binding
  against a partially updated map, and a lockstep test pins that every completed page-table
  operation (map, sparse map, unmap, remap) advances the generation. Adapted from Orchid's
  `buffer_cache: reuse storage bindings while GPU mappings are stable` change. `[verified:
  mapping-generation and lockstep unit tests; unverified: gameplay effect on target hardware]`
- **Game-directory updates are debounced by 30 ms.** Watcher bursts of both kinds (game
  directories and external content) are tracked independently and coalesce into one asynchronous
  rescan instead of repeatedly clearing and rebuilding the library. Manual and settings-driven
  refreshes remain immediate. `[verified: coalescer unit tests; unverified: under an OS
  filesystem watcher]`
- **The library refresh is incremental.** Rows are cached in memory for the session keyed by
  canonical path, file size and modification time, so a refresh re-parses only new or modified
  files. Play time is re-read when a row is rebuilt, boot support never depends on the cache, and
  the cache is cleared when keys or firmware are installed. Every refresh logs
  `library refresh: N entries, X reused, Y parsed, Z ms (reason: ...)`. `[verified: cache unit
  tests; unverified: large-library timing on target hardware]`
- **Diagnostic logs redact private identifiers**, including emulated console serials, device and
  account names, network-interface labels, configured endpoints, controller/audio identifiers, IP
  addresses, and MAC addresses. Address redaction is a single-pass scanner that no longer
  mistakes Vulkan/driver version numbers for IPv4 addresses (the old regexes redacted
  `Vulkan 1.3.280` and `551.86.0.0`). `[verified: 18-case unit test and a 100k-line benchmark
  printed in the CI log (locally 1578 ms regexes vs 46 ms scanner)]`
- **A built-in performance summary** for honest FPS measurement: Debug > Performance Summary
  (off / 10 s / 30 s), Ctrl+F10 for an on-demand window, or `VESHIRU_PERF_SUMMARY=<seconds>`.
  One fixed-format Info line per window with native FPS, nearest-rank frame-time percentiles,
  1%/0.1% lows, slow-frame counts, synchronous-readback waits, pipeline builds and generated
  presents. Off by default; a single branch when off. `[verified: format definitions and flag
  plumbing compile in CI; unverified: measured on target hardware]`

### Known issues

- Discord Rich Presence requires a user-supplied Application ID in Settings and is Windows-only in
  this build; it is off by default.
- The Windows production build of PR #22 was broken (`isRowHidden`, missing include); this release
  restores it. Main carried the broken commit, so 2.3.0 is the first release whose artifacts are
  expected to build since 2.2.0.

### Verified
- Unit tests run by the CI test job on the release head: Discord payload construction, escaping
  and version derivation (`src/tests/common/discord_payload.cpp`, 8 cases); watcher refresh
  coalescing (`src/tests/qt_common/refresh_coalescer.cpp`, 2 cases); the game-list version
  resolver (`src/tests/qt_common/game_version.cpp`, 5 cases); address redaction
  (`src/tests/common/address_redaction.cpp`, 18 cases plus a printed benchmark); the
  mapping-generation lockstep (`src/tests/video_core/memory_manager_runs.cpp`); the parse cache
  (`src/tests/qt_common/game_list_parse_cache.cpp`, 3 cases).
- The Windows clang-cl production build and the full test suite on the exact release commit.

### Unverified
- Live Discord behavior on a real desktop (no Application ID was supplied; none is bundled).
- GUI behavior of the Versioned List badge, the Debug > Performance Summary menu and Ctrl+F10.
- Watcher-driven refreshes under a real OS filesystem watcher, and large-library refresh timing.
- Any gameplay or FPS effect: no target-hardware measurement exists for this release.

### Off by default
- Discord Rich Presence (opt-in; requires a user-supplied Application ID in Settings).
- The periodic performance summary (off / 10 s / 30 s; Ctrl+F10 and VESHIRU_PERF_SUMMARY also
  available). When off it costs one atomic load per present.
- No experimental performance change from the 2.3 review is enabled in this release.

### Performance status

- The supplied 2.2.0 log shows the native game rate varying well below 30 FPS in gameplay even while
  frame generation queues extra presents. Its frame and GPU-readback diagnostics point to runtime
  workload bottlenecks, not a proven single fix. No general emulator-core optimization is claimed
  or a 30 FPS result promised without a repeatable scene benchmark. See
  [the 2.3 performance review](docs/2.3-performance-review.md).

## [2.2.0] - 2026-11-20

Every entry carries a tag. `[verified: <how>]` means it was run, or a CI job proved it; a green
CI means the code builds and the tests pass, not that a game or a controller behaves. `[unverified]`
means nobody has observed it.

### Added

- **HD rumble (off by default), for Xbox-style pads, Pro Controller / Joy-Con and DualSense.**
  The **HD Rumble...** button in the vibration settings opens it. Ported from Octelly's Eglantine
  `hdrumble-mvp` branch (samaBR85, hermes) and played by Three-Dola's RenHDrum v0.5.0, whose
  prebuilt `renhdrum.dll` now ships in the Windows packages (third-party binary, SHA-256 pinned
  in the release workflow, notices in `third_party_notices/RenHDrum.txt`). With the switch off,
  or without the DLL, rumble is played by the same code as in 2.1.0. Details and limits:
  [HD rumble on Xbox-style pads](https://github.com/2archiver/Veshiru/blob/v2.2.0/docs/Veshiru.md#hd-rumble-on-xbox-style-pads).
  - Xbox-style pads get a "Direct" mode mapped by Veshiru itself (low band to the heavy motor,
    high band to the light one) and RenHDrum's own mix as the alternative.
    `[verified: 14 unit test cases for the Direct mapping and the write scheduler, run by CI]`
    `[unverified on hardware]`: nobody has felt it on a controller, the PowerA wired Xbox One pad
    included. Eccentric-mass motors cannot reproduce HD rumble frequencies or very short ticks.
  - Motors are zeroed on pause, stop, exit, disconnect and when the feature is switched off, and
    every write expires after one second. `[verified: scheduler unit tests]` for the stop and the
    expiry logic; `[unverified]` on a real pad.
  - One Info log line per Xbox-style pad names the SDL input path and whether trigger motors are
    available; refused rumble writes are logged at most once every 10 seconds. `[unverified]`
  - RenHDrum mix, Pro Controller / Joy-Con and DualSense paths. `[unverified]`: the mapping is
    inside the DLL and none of these controllers was available.

### Changed

- **Mario Kart World, sparse texture tiles outside video memory are now reported.** When
  device-local memory runs out and tiles go to a non-device-local heap (the 2.1.0 behaviour,
  unchanged), the log gets a warning at most once every 10 seconds with the tiles and MiB placed
  there since the last report, the tiles no heap had room for, and the session totals; the totals
  are logged once more at shutdown. Counters only: no claim about frame rate is made, because
  none was measured. `[verified: 4 unit test cases for the counting and the rate limit, run by
  CI]` `[unverified]` in a game: nobody has seen the line in a Mario Kart World log yet.

- **`aoc:u` PrepareAddOnContent says whether the add-on exists.** It still always reports
  success, exactly as the stub did, so no title behaves differently. The log now has an Info line
  when the index names an add-on that ListAddOnContent lists for the calling title, and a warning
  with the number of listed add-ons when it does not (or when add-ons are disabled for the
  title). `[verified: 3 unit test cases for the index check, run by CI]` `[unverified]` in a
  game: no title that calls it was run.

- **Shader builds that a draw is waiting for run at normal thread priority (Windows).** Shader
  workers run below normal priority so that background builds give way to the game. A build was
  already moved to the front of the queue once a draw waited for it, but one that had started
  kept the low priority while the GPU thread was blocked on it. The worker running such a build
  is now raised until that stage ends; builds nothing has waited for are untouched. Taken from
  an owner's Donkey Kong Bananza log on a GTX 1650 laptop, where draws were held 48.5 s out of
  833 s for pipelines still building on a first run with an empty shader cache.
  `[verified: 6 unit test cases for when a worker is raised and when that ends, run by CI; the
  scheduler's 31 cases also pass under ThreadSanitizer in a Linux build]` `[unverified]` in a
  game: no frame time was measured before or after, and the log cannot say how much of the
  waiting was priority.
  It does not change the frame rate once shaders are built: that log's 14 FPS in gameplay is
  time on the GPU command threads, which this release does not address.
  [What the log shows](https://github.com/2archiver/Veshiru/blob/v2.2.0/docs/bananza-2.2-log-review.md).

### Build and packaging

- **The Windows packages bundle a third-party binary, `renhdrum.dll` (RenHDrum v0.5.0).** The
  release workflow that builds the packages fails unless the downloaded file has the SHA-256
  pinned in the workflow, is an x86-64 PE, exports the 18 functions Veshiru resolves by name, and
  is byte-for-byte the copy that ends up next to `veshiru.exe`. `[verified: those checks are
  steps of the workflow run that produced the packages of this release]` `[unverified]`: the
  library was never loaded or called by anyone working on this release.
- Every GitHub Action in the three workflows is pinned to a commit. `[verified: grep; the
  workflows ran]`

### Documentation

- The "`main.npdm` is parsed rather than assumed" entry was listed under 1.5.0, 1.6.0 and 1.8.0
  as well as 2.0.0. The fix first shipped in 2.0.0; the other three entries are removed.
  `[verified: commit range]`
- `docs/CI.md` said `build-check` runs the `tools/nx2` scripts. It does not, and the page now
  says so. `[verified: the workflow file]`

### Known gaps in this release

- The written brief for 2.2.0 was lost while the work was in progress and could not be recovered
  from the repository. Its sections 3 and 7, part of 6 and 8, and its release gates G1 to G6 are
  unknown, so nothing was implemented for them and nothing here claims they were met. The owner
  chose to release without them, against a substitute list of six checks.
  [The 2.2.0 report](https://github.com/2archiver/Veshiru/blob/v2.2.0/docs/2.2-report.md)
  lists what is known, what is not, and those checks.
- Nothing in this release was tried on a controller or in a game, and no performance figure
  was measured for it.

## [2.1.0] - 2026-11-20

### Fixed (source-level verification)

- Zero or absent DLC metadata no longer produces a zero AOC base. Use a matching carried
  add-on's namespace or the conventional application DLC base; preserve non-zero metadata.
  Populate the base in synthesized NUP control data too. Pin its NACP offset at `0x3070`.

### Changed (UNVERIFIED - needs runtime test)

- Donkey Kong Bananza: log the returned base and the actual carried/requested IDs, and return
  FS TargetNotFound for missing data storage. **Reaching the menu is unverified.**
- Mario Kart World: `MemoryAllocator::AllocateSparseMemory` tries a compatible non-local type
  within budget after device-local exhaustion, before rolling back a sparse tile upload. The
  GTX 1650 log recorded 213 failed tile allocations. No same-scene FPS measurement yet.

### Known issues and credits

- Guest software can still abort on a missing required add-on. GPU paging and readback stalls
  are still possible; no changes to frame generation, shader cache, JIT, or PGO profiles.
- Thanks to Orchid, Lichii (both forks) and Eglantine PR #877 for DLC metadata precedents.
  See [the investigation and retest plan](docs/2.1-investigation.md) for evidence and limitations.

## [2.0.0] - 2026-11-20

### Memory: one VRAM policy instead of three fighting margins

- **Removed the 2,048 MiB "keep free" behaviour**: Veshiru 1.x stacked three margins under the
  driver budget (a base share, a reaction to every allocation that missed the budget, and a reserve
  for the allocator's block space). They reacted to each other: a miss raised the margin by
  256–512 MiB, the raised margin made the next allocations miss, and on a 4 GB card the margin
  reached its 2 GiB cap, so the cache held half the card free and re-decoded textures every frame
  (`Out of device memory: keeping 2048 MiB more free` once per few hundred milliseconds in the
  supplied log). A single `Common::VramPolicy` now sizes the reserve from the driver budget alone:
  an eighth of it, at most 1 GiB — about 387 MiB on the GTX 1650's ~3 GiB budget, so the texture
  cache may fill ~2,709 MiB instead of ~1,734 MiB. The reserve settles instead of ratcheting up.
- **Removed the dead allocator-pressure feedback**: `runtime.MemoryPressureEvents()`, the
  `pressure_events` counter behind it and the unused `pressure_margin`, `pressure_quiet_frames`,
  `slack_margin` and `seen_pressure_events` state are gone. An allocation that still misses the
  budget is served by the allocator's existing relax/try-fallback path, which did not need the
  margin loop.
- **Small images no longer count as VRAM pressure**: every `is over the memory budget; allocating
  it anyway` line in the supplied Mario Kart log was the same 64x64, 7-level depth image — 21 KiB.
  The Vulkan allocator's own budget estimate refused it, which counted as pressure and made the
  texture cache evict recently used images. Images that cannot exceed 4 MiB now skip the budget
  check and fail only if the allocation really fails.
- **Removed the second hidden cap**: a discrete GPU's budget was capped again at 6 GiB plus 1 GiB
  per resolution scale step unless *VRAM Usage Mode* was *Aggressive*. On a 12 GB card that left
  over 4 GiB unused while the cache evicted to stay under the cap. The driver budget less the
  reserve is now the whole answer.

### Frame delivery: fewer hitches while playing

- **NVIDIA pipeline-compile workers**: the driver stage of the pipeline build
  (`vkCreateGraphicsPipelines`/`vkCreateComputePipelines`) took 201 ms at the median in the supplied
  log with six workers on a 12-thread laptop. NVIDIA's driver serialises that work behind an
  internal lock, so the extra workers only queued while holding their shaders' memory. NVIDIA now
  runs two driver workers; other vendors keep the previous scaling. The previously dead
  `has_broken_parallel_compiling` flag is now set for Intel's Windows driver, which shares the lock
  too and keeps one worker.
- **NUP decompression batching**: `DecodeTo` released and re-acquired the member's lock once per
  512 KiB chunk, so one sequential read of a big asset made dozens of turns: the log shows
  `Archive.min.bntx.zs` (38.6 MiB) taking 514 ms, `CmnTex_Tera_Product_Proc_Nrm.bntx.zs` 228 ms and
  `main` 193 ms on the thread that asked for the bytes. A read now decodes up to 16 chunks per turn,
  which is five turns for that 38.6 MiB file instead of 77, while still yielding to another reader.

### Profile applet: no more stale black frame

- **Compositor presents when the visible layer set changes**: `HardwareComposer::ComposeLocked` only
  presented when a producer handed over a new buffer. A layer that just became visible (the profile
  applet over Mario Kart World) or went away left the previous composite on screen until the next
  buffer arrived — the reported two-second black frame. The composer now also presents when the set
  of layers that should be on screen differs from what the frame can show, without consuming extra
  producer buffers.

### Game list: a file that goes missing says so

- **Moved or deleted game files are reported**: a title whose file moved or was deleted simply
  stopped appearing, with nothing to distinguish it from never having been added — the reported
  "I deleted my MKW `.nup` and the game vanished". The worker keeps the paths the last scan listed
  and, on the next scan, lists a **Missing** row for each one now absent from a directory still
  being scanned, with its old location and a note that saves live in the NAND save data, not in the
  game file. Removing a folder from the game list stays silent, since that is not a game going
  missing.

### Settings

- **Memory knobs behind "Show memory expert options"**: *VRAM Usage Mode*, *VRAM Reserve* and
  *Texture Cache Memory Limit* leave the normal Advanced tab and appear only when that box is
  ticked (or when a per-game/global override already exists, so an existing choice stays editable).
  Veshiru sizes this automatically from the GPU's driver budget; showing the knobs invited users to
  cap the cache at 2 GiB and stutter.

### Boot

- **`main.npdm` is parsed rather than assumed**: the NCA loader read the eight bytes at offset
  0x28 as a heap size without checking the `META` magic, and the supplied HOME Menu log shows a
  file where that read produced `0x7463656c` — the ASCII bytes of a text field — as a 1.8 GiB heap,
  which then sized the pointer buffer for a heap that does not exist. The heap size is now read
  only from a real NPDM, and anything unreasonable falls back to the default pointer buffer.

### Tests

- Added `src/tests/common/vram_policy.cpp`, covering the reserve, the critical threshold, and the
  4 GB case the report described (the cache keeps more than 2 GiB of a ~3 GiB budget).

## [1.9.0] - 2026-11-18

### The Legend of Zelda: Ocarina of Time & 4–8 GiB GPU Performance

- **Play Report (`prepo`) command `10500` support**: Implemented `SaveReport` command `10500` on
  `prepo` (eliminating fatal guest IPC panic `1A80A` during Ocarina of Time sessions) and added
  domain request error naming in `hle_ipc` for clearer diagnostics.
- **Anti-gloom async pipeline & compute protection**: Stopped asynchronous draw and compute skip
  policies from dropping unbuilt storage-image-writing graphics draws or image-only tonemapping,
  auto-exposure, and lighting compute dispatches, preventing temporarily dark or gloomy scene
  transitions while shaders compile in the background.
- **4 GiB VRAM ASTC→BCn chunked transcoding & staging safety**: Split large multi-layer GPU
  ASTC→BCn transcodes into VRAM-tiered 32/48/64 MiB layer chunks with post-decode in-flight
  throttling (fixing cold-cache staging buffer reuse corruption and mid-batch pipeline stalls),
  automatic queue-drain retry on transient `VK_ERROR_OUT_OF_DEVICE_MEMORY`, and inter-chunk staging
  flushes on sub-5 GiB GPUs, while keeping dedicated transient RGBA8 scratch allocations from
  falsely triggering persistent texture pressure eviction.
- **Unified-RAM / iGPU budget scaling (no more 2,048 MiB UMA & 4 GiB caps)**: Sized integrated and
  unified-memory GPUs across both BIOS UMA carveouts and shared system GPU heaps scaled to total
  unified RAM (plus full dedicated BIOS UMA utilization on handhelds and 24–128 GiB APUs), unlocked
  the *Texture Cache Memory Limit* UI spinbox up to the full unified memory ceiling instead of
  clamping at 512/2,048/4,096 MiB, and expanded live iGPU budgets cleanly when an explicit cache
  limit is configured while preserving host commit-room protection.
- **`v1.8.0` frame-time & streaming regression fixes**: Replaced four per-frame full-LRU texture
  walks (`DeleteSupersededImages`, `RetireStaleTargets`, and `BadOverlap` GC passes) with an O(1)
  dense overlapping-image index, tracked in-flight background `vkFreeMemory` bytes per heap so
  async frees never trigger phantom VRAM eviction loops or false budget pressure, eliminated
  duplicate `VkImage` creation in render-target allocation and raised device-buffer pool blocks to
  8 MiB, gated Windows `PrefaultGuestMemory` with a `K32QueryWorkingSetEx` residency check and
  zero-allocation contiguous iteration, switched Windows `RealVfsFilesystem` read hits to shared
  locking with `FILE_SKIP_SET_EVENT_ON_HANDLE`, short-circuited capped speculative readback walks,
  and stopped shared-cache JIT invalidations of uncompiled pages from halting running CPU cores.
- **Transient render-target & texture cache optimizations**: Skipped redundant guest uploads for
  new single-level 2D render targets completely covered by prior GPU-written images, added a fast
  path with per-frame LRU deduplication in `PrepareImage`, cached graphics descriptor table host
  page pointers with 64-bit word comparison, and enabled depth/stencil-write render-pass tracking
  to avoid unneeded feedback-loop transitions.
- **DMA pushbuffer, staging pool & cyclic readback speedups**: Restricted per-entry pushbuffer
  writer sync waits to titles requiring them, skipped unnecessary dirty checks when record reads
  are bypassed, switched deferred Vulkan staging buffer reclamation to sorted tick binary search,
  and pre-armed sequential GPU-to-CPU ring-buffer readback pages on step detection to cut first-hit
  synchronous CPU readback stalls.
- **Configurable VRAM Reserve (`vram_reserve_mib`) & Ocarina of Time AA tip**: Added a **VRAM
  Reserve** setting under *Settings → Graphics → Advanced* (`Auto` default: 1/8 of driver budget
  up to 1,024 MiB) so 4–8 GiB GPUs can reclaim extra headroom for textures, and added an
  `EDEN_NX2_OOT_AA=0` override matching *Settings → Graphics → Ocarina of Time anti-aliasing → No
  sharpening* (recommended on 4–6 GiB GPUs such as GTX 1650 to bypass three post-process compute
  passes for substantial GPU frame-time savings).

### Vulkan, SPIR-V & Texture Compatibility

- **Lean multi-buffer SPIR-V global-memory helpers**: Marked generated multi-buffer global-memory
  load, store, atomic, and CAS helper functions `DontInline` across classic graphics stages while
  keeping single-buffer routes (including NVIDIA `OpSelect` single-buffer compute shaders),
  branch-routed `Compute`, `Task`, `Mesh`, and emulated mesh-as-compute shaders inline, slashing
  SPIR-V bloat and pipeline compile times while preserving Ocarina of Time foliage and tree
  accuracy.
- **AMD mesh-shader fallback & NVIDIA driver reporting**: Enabled compute mesh-shader fallback
  properly on AMD hardware where needed, formatted NVIDIA proprietary driver versions using their
  10-8-8-6 bit scheme, added a quiet `A8B8G8R8_UNORM` fallback for zeroed guest texture headers,
  and gated byte-offset texture header handles strictly to titles that use them.

### Switch HOME Menu (`qlaunch`) Full Library & `.nup` / `.nx` Integration

- **Full `.nup`, `.nx`, NSP, XCI & NRO discovery on HOME Menu**: Synthesized decrypted Control NCAs
  with locale-normalized NACP metadata, cached HD artwork fallback, and strict ≤128 KiB baseline
  JPEG icons (with automatic PNG/JPEG transcoding and procedural fallback tiles) so Switch 1 and
  Switch 2 `.nup` and `.nx` packages, uninstalled containers, and homebrew appear on HOME Menu with
  titles, publishers, display versions, real occupied sizes, and artwork — including via `-qlaunch`
  and regardless of external-content directory settings.
- **Switch 2 title aliasing & seamless frontend launch handoff**: Deterministically aliased Switch
  2 `0x0400...` Program IDs onto HOME Menu-compatible IDs exclusively for system applets, fixed a
  byte-indexing bug in `ListApplicationIcon` and transfer-memory handling in
  `ListApplicationTitle`, deduplicated multi-source application records, and routed HOME Menu game
  launches through the frontend with preselected user profile preservation, full per-game settings,
  and Switch 2 extended DRAM.
- **HOME Menu, User Page & Power Menu polish**: Implemented missing `ns`, `am`, `acc`, and `friend`
  calls (`GetNintendoAccountUserResourceCache`, `GetPlayHistoryStatistics`, `IGlobalStateController`
  sleep/reboot handlers, rights/record/gamecard queries), guarded non-NCA manual provider lookups
  and embedded `GRenderWindow` handle connections, eliminated duplicate HLE shutdown stops, added
  friendly log names for firmware applets, and cleaned up false-alarm avatar and network log spam.

## [1.8.0] - 2026-11-18

### Mario Kart World & Switch 2 Frame-Time Improvements

- **Cyclic GPU-to-CPU readback tracking and coalescing**: Expanded learned readback page tracking
  from 512 to 4,096 pages (up to 24 MiB/frame) so multi-thousand-page Switch 2 compute culling and
  visibility rings remain warm across wrap-arounds instead of dropping back to synchronous CPU
  readback flushes. Contiguous early-download pages are merged into single copy spans, same-buffer
  readback copies batch into one download call, and speculative `cpu_read_ranges` prefetching is
  bounded to a forward-biased 2 MiB window so isolated 4 KiB reads do not stall on multi-megabyte
  buffers.
- **Present fence pacing on Mario Kart World**: Adaptive `nx2:vi2` presentation now skips the
  blocked 3–4 ms current-frame suspension probe when Mario Kart World's current frame fence is
  still waiting on a post-present CPU semaphore release, pacing directly against the previous
  frame's fence while keeping immediate pass-through when the current fence is already signaled.
- **Unreported occlusion query suppression**: When a guest leaves Z-pass pixel counting enabled past
  the 1,024-slot overflow guard without resetting or reporting, host Vulkan occlusion queries now
  stay paused until the next guest reset or report instead of repeatedly cycling query pools.
- **Parallel read-only Windows VFS I/O**: Read-only `RealVfsFile` reads on Windows now run through
  cached, reference-counted overlapped file handles (up to 4,096 open handles independent of the C
  runtime `FILE*` cap) without holding `RealVfsFilesystem::list_lock` across disk I/O, allowing
  concurrent multi-core RomFS, audio, and video streaming while cleanly releasing cached handles on
  file and directory mutations.

### Vulkan Renderer, Memory & Cache Efficiency

- **Shader stage translation cache**: Added a thread-safe `StageCache` with RAM-tiered capacity
  that deduplicates translated IR and zstd-compressed emitted SPIR-V across pipelines sharing stage
  programs and constant/resource reads, accelerating shader compilation and cold pipeline builds.
- **Vulkan descriptor, layout & render-pass overhead reductions**: Added cached `VkPipelineLayout`
  reuse, tighter fast-draw uniform and storage buffer pathways, render-pass retention across safe
  state transitions, and async draw/dispatch discard policy for unbuilt Switch 2 compute dispatches
  whose output buffers already hold GPU data and color draws targeting historical render targets.
- **Texture, ASTC & low-VRAM management**: Improved 4 GB and tight-VRAM buffer/texture garbage
  collection guards so device-pressure collection avoids stalling on live GPU-written working sets,
  offloaded deferred Vulkan memory frees to a background worker, tracked stale render targets and
  superseded images safely, checked resolution-scaled image fit before allocation, and optimized
  ASTC upload and opaque-alpha handling.
- **DMA copy hazard & shader cache robustness**: Tracked GPU-written destination subranges across
  buffer `DMACopy` operations so guest memory and texture uploads never read stale bytes, and
  chunked large shader cache v2 reads cleanly past 2 GiB on Windows.

### Shader Recompiler, CPU JIT & System Services

- **Ampere shader compiler improvements**: Expanded NVIDIA global-memory buffer routing and
  non-inlined bound-buffer selection helpers, added stage-buffer output (`ISBE`) and additional
  Ampere instruction lowerings, and reduced redundant pass overhead during shader translation.
- **CPU, host memory & NX2 services**: Added shared x86-64 Dynarmic JIT cache reuse, guest memory
  prefaulting and faster Windows memory/zero-page queries, GPU-only region tracking, VP9 range
  encoder fixes, and `nx2:gsv` service stability improvements.

### Tests

- Added and expanded Catch2 test coverage for large cyclic readback rings and forward-windowed
  speculative downloads, `nx2:vi2` present fence planning, concurrent Windows `RealVfsFile` reads
  and filesystem mutations, `StageCache` translation reuse, `PipelineLayoutCache`, stale render
  targets, superseded images, scaled image sizing, ASTC opacity, Ampere stage-buffer outputs, async
  draw/dispatch policy, VP9 range encoding, GPU-only regions, and shared x64 JIT caches.

## [1.7.0] - 2026-11-18

### Native Windows diagnostics

- Replaced the Qt imitation terminal and logo with the standard Windows console. The Qt UI stays
  available. Normal output is white, warnings are yellow, and errors are red on a Windows
  console; redirects receive plain UTF-8. Added `--console`, `--no-console`, `--log-level` and
  `--log-file`, bounded asynchronous logging, and orderly Ctrl+C/Ctrl+Break handling.
- **Save Diagnostic Log…** replaces the export from the old console window. Logs retain build,
  host and configured-renderer diagnostics and redact common host paths and credential fields.

### Performance and frame generation

- Shallow library discovery no longer enumerates irrelevant assets inside immediate game folders.
  In the synthetic 110-title fixture, discovery median was **10.70–10.96 ms → 0.65–0.68 ms**,
  with identical candidate and directory-watch counts. This is not startup or gameplay FPS evidence.
- Open-Frame-Gen checks Vulkan device and image capabilities, pauses outside SDR, and falls back to
  game frames after preparation failures. Optional extra frames don't wait for presentation fences.
  Telemetry separates game FPS, queued generation, and original/generated Vulkan presents; the
  latter are not display scanout measurements. Display pacing and input latency still require a
  hardware pass. Packaged notices are included for the verified Nano weights.

### Artwork and upgrading

- Library discovery and startup no longer download artwork. Existing HD sidecars, custom artwork
  and container icons remain usable offline; online lookup is disabled in standard builds pending
  provider validation. No new API keys are saved to the profile.
- Keep a profile backup before upgrading. No save or game-content migration is required by these
  changes. To roll back, use the previous verified build and the unchanged profile (or its backup).
  The previous build may resume its original artwork-network behavior and console UI.
- [1.7 validation and release gate](docs/performance/1.7-validation.md): download-only CI packages
  can be checked without creating a release or tag. Windows and matched hardware validation remain
  release gates.

## [1.6.0] - 2026-11-17

### Ryujinx-Inspired Startup Console

- **Authentic terminal console at launch**: Veshiru now opens a dedicated startup console window
  automatically when the emulator launches, recreating the simple console experience of
  Ryujinx/Ryubing.
  - Pure black background with traditional CMD-style white, yellow and red text on a clean
    monospaced terminal surface (no gradients, borders or decorative styling).
  - Large, custom Veshiru ASCII logo printed at startup, followed by a compact system summary
    (CPU, cores/threads, OS, RAM/swap, Vulkan GPU) and a small version/build identifier
    (`Veshiru v1.6.0 | build | commit | date`).
  - Timestamped startup logs streamed live from the existing `Common::Log` live-console backend:
    white for INFO/SUCCESS, yellow for WARN, red for ERROR.
  - The console stays open throughout the application's runtime; closing it only hides it while
    log capture keeps running, and it can be reopened from the View > Console menu.
  - Reuses the existing logging and startup infrastructure — the live console backend is now
    refcounted so the diagnostic console window and the startup console can share it without one
    closing stopping the other.

### Game List Artwork & Ocarina of Time Online Lookup

- **Fixed Ocarina of Time artwork refresh and online lookup (regression from 1.5)**:
  - Dump-filename and platform-tagged queries such as `The Legend of Zelda Ocarina of Time Switch 2`
    now resolve to the canonical `The Legend of Zelda: Ocarina of Time` title (trademark symbols
    stripped, `Switch 2`/`NX2` platform tags dropped, series+subtitle catalog reconstruction), so the
    keyless Libretro/Wikipedia fallbacks receive the exact boxart name.
  - Added aliases for the full colon-less Zelda/OOT slugs and the `Nintendo Welcome Tour` form.
  - Wikipedia image hosts (`thumb.wikimedia.org`) are now allowlisted so REST-summary thumbnails
    resolve as well as `originalimage`.
  - nlib Title-ID icon URLs advertised over plain HTTP are upgraded to HTTPS so they pass through
    the validated, CA-checked request path.
  - Successful artwork resolutions are logged (`Artwork lookup ... resolved from <source>`) so the
    startup console and session log show where each icon came from.

### Tests

- Expanded the `artwork_cache` Catch2 suite with OOT refresh regressions: platform-tagged dump
  filenames, trademark stripping, series+subtitle reconstruction, and the bare-franchise guard.

## [1.5.0] - 2026-11-16

### Frame Generation, Pacing & Present Scheduling

- **Stable `FrameGenPacer` under real-world gameplay variance & hitches**:
  - Replaced single-frame reset triggers with hysteresis-based hitch handling: isolated shader
    compile or streaming hitches (`100–400 ms`) now skip generation for that single frame without
    destroying active generation levels or poisoning exponential backoff; only genuine loading
    stalls (`>= 400 ms`) reset active pacing and clear stale backoff for quick post-load recovery.
  - Raised frame-time variance tolerance (`35%` jitter window vs the previous `15%`), added a
    per-level probe-failure table (`LevelFailures`) so rejecting a higher multiplier (e.g. `2x`)
    no longer drops a healthy lower multiplier (e.g. `1x`), and added a base-FPS collapse guard
    that rejects probes which tank real game FPS while chasing 60 FPS.
  - Added per-frame `FreeFrames()` display-capacity trimming (`GenerationsWithoutWaiting`) and one
    extra spare frame in `PresentManager::SetImageCount()` so generated frames never starve or
    block the next real game frame on 60 Hz FIFO displays.
  - Replaced raw swapchain-acquire throttling with `FramePacer` (`frame_pacer.h`), pacing by real
    game frames and dividing each frame slot evenly across `game_frame_presents` so 30/60/90/120
    FPS pacing targets work accurately alongside frame generation.
  - Updated `FrameGen::LogActivity()` to report separate `game FPS + generated FPS = output FPS`,
    current multiplier limit, hitch skips, and display trims.
- **Open-Frame-Gen zero-allocation warp descriptor caching**: pre-allocated a 16-slot cached warp
  descriptor set table in `OpenFrameGen` keyed by `(prev_slot, destination, destination_view)`,
  eliminating per-frame descriptor allocations and `vkUpdateDescriptorSets` churn during active
  neural optical-flow generation.

### Vulkan Sync, Memory Translation & General FPS

- **Present-fence handoff ordering (`DueComposites`)**: routed all `Renderer::Composite` calls
  through a thread-safe ordered queue (`VideoCommon::DueComposites` + `GpuSplit::OwnsScheduler()`)
  so present fences signalled from service threads always composite on the scheduler owner in
  exact fence order without overlapping or racing command recording (upstream `#1992`/`#1996`).
- **Batched Switch 2 command-list copies & post-sync reads**: gated `SubmitNx2ListCopies()` on
  `!scheduler.DeferFlush()` so compute/command-list scenes batch submissions instead of flushing
  thousands of times per second, and allowed `Nx2ReadListCopy()` to reuse up-to-date copies for
  `draw_written` pages past host sync without forcing `Scheduler::Finish()` (`#2006`/`#2007`).
- **OOM staging recovery without splitting open command buffers**: `StagingBufferPool::ReleaseMemory()`
  now waits only on already-submitted GPU ticks (`CurrentTick() - 1`) without submitting the
  currently recording command buffer, preserving in-progress draw/dispatch bindings (`#1993`/`#1997`).
- **Faster GPU memory translation & submapped range queries**:
  - Added a lock-free per-thread 2048-entry `GpuToCpuAddress` translation cache keyed by
    `map_serial` (with `EDEN_NX2_NO_TRANSLATION_CACHE=1` escape hatch).
  - Stored `device_addr` in `MappingSnapshot::Run` and switched `GetSubmappedRange` /
    `GetSubmappedDeviceRange` to O(log R) binary search over runs (`SubmappedRangeFromRuns`,
    `#1820`), eliminating per-page table walks during buffer/texture binding.
  - *Note on correctness*: Eglantine's `HotPages` (`f27522bfb`) was intentionally not ported
    because unprotecting rewritten guest pages after a single per-frame upload allows subsequent
    mid-frame CPU writes to go untrapped and render stale GPU data.
- **Sampled CPU readback telemetry**: replaced the unconditional 1-in-64 `CPU read of GPU-written
  memory` `LOG_INFO` spam in `GPU::Impl::OnCPURead` with a lock-free atomic 10-second summary
  reporting total reads, sync GPU waits vs async in-flight hits, MiB transferred, and avg/max
  latencies.

### Shader Compilation, Pipeline Cache & 4 GB VRAM Management

- **Native mesh pipeline deduplication (`MeshVertexInputs`, `#2012`)**: lent the first seen
  leftover vertex input state to subsequent native mesh draw keys so unrelated vertex input
  registers no longer split identical mesh pipelines into redundant driver compiles (cutting
  duplicate mesh compiles in titles such as Ocarina of Time and Switch 2 mesh-shader workloads).
- **Safe driver pipeline cache persistence (`#1838`)**: added `PrebuildStartsWithBootBuilds()` so
  drivers that cannot safely read `VkPipelineCache` concurrently with builds (e.g. Intel Windows)
  persist boot and precache driver caches synchronously before starting background prebuilds.
- **4 GB GPU / DXGI budget stabilization & sparse OOM feedback**:
  - Ported `RetentionBudget()` low-water tracking with `16 MiB` upward hysteresis per 30-frame
    check (`#1860`) so Windows DXGI budget fluctuations no longer trigger texture eviction/re-upload
    thrashing.
  - Made `TextureCache` `pressure_margin` proportional on `<= 4 GiB` GPUs (`+256 MiB` step,
    `-64 MiB` relax, `2 GiB` cap vs `+512 MiB` / `-128 MiB` / `3 GiB` on larger GPUs), wired
    `MemoryAllocator::AllocateSparseMemory` OOM failures to increment `pressure_events`, and
    deduplicated `TrimmedHostInfo` via `HostInfoForOffset` to eliminate repeated ASTC trim warnings.

### Game List Artwork & Ocarina of Time Icon Refresh

- **Fixed wrong-game matching and stale icon refreshes**:
  - Hardened `ScoreArtworkCandidate` with a subtitle guard, extra significant candidate word
    penalties, restricted prefix matching, and clean subtitle-complete matching so `"The Legend of
    Zelda: Ocarina of Time"` (`0400486024DEC000`) can never match bare `"The Legend of Zelda"` or
    unrelated Zelda entries, and `"Hyrule Warriors: Age of Imprisonment"` cannot match `"Age of
    Calamity"`.
  - Switched `switchiconshowdown.com` secondary queries from the bare series prefix before `:` to
    the distinctive subtitle after `:` (`ExtractSubtitleQuery`).
  - Added No-Intro naming normalization (`BuildLibretroNameVariants`: `": "` -> `" - "`, leading
    `"The "` -> `", The"`) across Libretro Nintendo Switch, N64, 3DS, and GameCube boxart
    collections, plus a MediaWiki Action API `pageimages` fallback after Wikipedia REST summary.
  - Replaced `cpp-httplib`'s `set_follow_location(true)` with a validated `<= 4`-hop HTTPS
    redirect loop that reloads the bundled OpenSSL CA store (`VESHIRU_BUNDLED_OPENSSL`) on
    cross-host redirects and strips SteamGridDB bearer tokens outside `steamgriddb.com`.
  - Updated `RefreshGameArtwork` to clear cached sidecar PNG/JSON, failure cooldowns, and
    `game_list/<TID>.jpeg` thumbnails before searching, resolve canonical catalog titles, and
    overwrite stale wrong `TitleRole` values (`force_title = true`).
  - Propagated `package.title_id` through `FileSys::Nup::ProbeNupMetadata` into
    `NupEditDialog::FindIcon()` so NUP metadata icon lookups use the exact Program ID.

### Tests

- Expanded Catch2 unit test coverage across `frame_gen_pacer` (14 cases including `FramePacer` and
  `GenerationsWithoutWaiting`), `due_composites` (3 multithreaded ordering cases),
  `mesh_vertex_input` (4 deduplication cases), `eviction_age` (`RetentionBudget`),
  `pipeline_eviction_policy` (`PrebuildStartsWithBootBuilds`), `memory_manager_runs`
  (`GetSubmappedRange` / `GetSubmappedDeviceRange`), `vulkan_buffer_oom` (`ReleaseMemory`), and
  `artwork_cache` (OOT / Hyrule Warriors scoring, subtitle extraction, No-Intro Libretro variants,
  and cache clearing).

## [1.4.0] - 2026-11-16

### Open-Frame-Gen, FSR3 & Frame Generation Pacing

- **Low-VRAM tiled Open-Frame-Gen shaders (2.5x lower activation footprint)**: fused channel-tiled
  workgroups (`open_frame_gen_{pw1x1,head}.comp`) cut 1080p intermediate SSBO allocation to ~106 MiB
  with bit-exact numerical equivalence, keeping neural frame generation comfortable on 4 GB GPUs
  such as the GTX 1650.
- **Zero-idle overhead & smooth pacing**: added idle/at-target bypass, swapchain-level bypass when
  frame generation is inactive, hysteresis and exponential backoff in `FrameGenPacer`, immediate
  `DispatchWork()` scheduling, and `IsReady()` gating so menus and at-target gameplay incur zero
  optical-flow GPU cost.
- **Synchronization, staging memory & HDR correctness**:
  - Fixed Vulkan Sync2 / `Generate()` barriers and `free_mutex` wait synchronization in the present
    manager to prevent frame-gen presentation stalls and data races.
  - Made Open-Frame-Gen's ~352 KiB weights upload staging buffer lazy (allocated only on first
    optical-flow dispatch) and released promptly as soon as its upload tick retires.
  - Added smooth perceptual scRGB soft-compression in `open_frame_gen_prep.comp` for
    `VK_FORMAT_R16G16B16A16_SFLOAT` HDR swapchains so highlights above 80 nits no longer hard-clip
    to `[0, 1]` during motion estimation, while keeping SDR and HDR10 PQ paths unchanged.

### Switch 2 GPU Pipeline, Thread Split, ASTC & 4 GB VRAM Budgeting

- **Parallel multi-stage native shader translation**: raised `MaxFlushedTexturePoolBytes` from
  1 MiB to 8 MiB in `vk_pipeline_cache.cpp` so Switch 2 titles with 4+ MiB texture descriptor pools
  (such as Mario Kart World's 4.20 MiB pool) translate graphics shader stages concurrently on CPU
  worker threads instead of falling back to single-threaded GPU-thread stalls.
- **Three-stage GPU thread split hardening**: reset `wait_target`, `hook_requested`, `back_quiet`,
  and `drain_quiet_requested` cleanly in `GpuSplit::Stop()`, eliminated a mid-batch `Drain()` /
  `RequestIdleHook()` 8192-iteration spin race in `BackLoop()`, and added multi-session Catch2
  synchronization tests.
- **ASTC CPU & GPU decode performance + test suite**: added a 2048-entry block-mode LUT, exact
  integer LDR interpolation (eliminating per-channel `double` divisions), single-partition and
  coarse row-band worker batching (2.2x faster on small mips, bit-exact across 16,384 mixed blocks),
  CPU HDR void-extent support, GPU shader endpoint hoisting in `astc_decoder.comp`, and a dedicated
  `astc_decode.cpp` Catch2 suite covering 4x4 through 12x12 footprints.
- **4 GB GPU (GTX 1650) VRAM budgeting**: lowered the texture cache's dynamic `VK_EXT_memory_budget`
  tracking floor from 2 GiB to 1 GiB (with underflow guards), scaled Switch 2 native buffer-cache GC
  thresholds by VRAM tier (`192/384 MiB` on `<= 4.5 GiB` cards with device-pressure cooperation,
  `320/640 MiB` on 6 GB, `512 MiB / 1 GiB` on 8+ GB), and added a `128 MiB` trimmed ASTC array
  ceiling for `< 5 GiB` GPUs.
- **Upstream Switch 2 rendering & memory updates**: integrated `DrawIndexedIndirect`, native tiling
  unswizzle fixes, `a829b346` / `662af0bf` / `b54d1f06` / `a310a7e9` / PR `#890` video core and
  host memory improvements, and fixed a `constexpr` compilation bug in `textures/decoders.cpp`.

### Game List Artwork, Eglantine Linking, Updater & Packaging Fixes

- **Artwork & NUP icon fixes (1.3 audit Bugs #1, #3, #4)**: fixed stale icon caching, NUP
  container icon loading, and background artwork refresh/retry behavior; ensured `veshiru-cmd.exe`
  builds with the Windows console subsystem.
- **Eglantine linking & first-launch migration safety (Bug #2)**:
  - Removed `ASSERT(uuid)` crash in `GetProfileID()`, guarded `program_id == 0` in `Link to Eglantine`,
    and added automatic Eglantine profile UUID resolution (`profiles.dat` + save directory scan)
    with full UTF-8 / wide-path support for non-ASCII Windows user profiles.
  - Prevented `UserDataMigrator` from throwing uncaught exceptions out of `MainWindow`'s constructor
    and allowed existing interior directory junctions when linking a legacy profile (`Strategy::Link`).
- **Configuration, updater & Windows packaging fixes (Audit B1, B2, B4, B5, B6)**:
  - Removed hardcoded `EDEN_NX2_NUP_CACHE_MIB=1024` from `dist/nx2_switches.txt` so 24+ GiB systems
    auto-scale to 1536 MiB, and added `VESHIRU_*` to the startup switch allowlist.
  - Ensured `veshiru-updater.exe` overrides global `/MD` with `/MT` for standalone execution from
    `%TEMP%`, handles `OpenProcess` `ERROR_ACCESS_DENIED` safely without racing file replacement,
    and falls back to `SHA256SUMS.txt` when GitHub's `asset["digest"]` field is absent.
  - Passed `--plugindir build/release/bin/plugins` to `windeployqt` in `release-binaries.yml` to
    eliminate duplicate root Qt plugin directories.
  - Rewrote `tools/windows/merge-pgo-profiles.ps1` to balance sessions by 64-bit summed per-function
    volume with bounded weights and subsystem coverage reporting.

## [1.3.0] - 2026-11-16

### Frame Generation & Vulkan Rendering

- **Open-Frame-Gen (`Frame Generation > Open-Frame-Gen (Neural Optical Flow)`)**: added a native
  Vulkan compute implementation of the MIT-licensed `Open-Frame-Gen` `NanoModel` optical-flow
  U-Net alongside LS1 (`Lossless Scaling`). Runs six precompiled SPIR-V compute passes with
  embedded BatchNorm-folded FP16 weights (~88K parameters), Squeeze-and-Excitation channel
  attention, bidirectional occlusion-masked warping and RCAS sharpening — no Python, CUDA or
  TensorRT dependencies required.
- **Native asynchronous shader/pipeline compilation & Switch 2 GPU compatibility**: integrated
  upstream Lichii (`#948`–`#1907`) and Eglantine (`65f5650aa9`, `09cc3d1dc9`) Vulkan, Maxwell/Ampere
  shader lowering, `SET_SCISSOR` stride, `RenderTargetState` layout synchronization, `R16G16B16A16_SFLOAT`
  HDR swapchain preservation (Mario Kart World), staging-buffer bounded trimming, sparse/null image
  safety and `ShaderCacheV2` pipeline remapping while preserving Veshiru's 3-stage front/back GPU
  thread split.

### High-Resolution Game List Artwork

- **Persistent HD artwork sidecar cache**: fetched game icons are now stored lossless at full
  resolution (up to 512x512 PNG) under `%APPDATA%\veshiru\cache\game_list\artwork\<title_id>.png`
  instead of only writing 256x256 JPEG overrides, and are rendered crisp on Windows HiDPI displays
  via `devicePixelRatioF()`.
- **Accurate Switch 1 & Switch 2 artwork lookup**: `IconSearch` now resolves Nintendo CDN icons by
  16-hex Title ID first before falling back to an edition-aware scored title matcher (`Nintendo Switch 2 Edition`,
  Deluxe/Demo/Region disambiguation), silently auto-fetches missing icons in the background, and
  adds **Refresh Game Artwork** to the game-list context menu.
- **Full-resolution NUP container icons**: `AppLoader_NUP` now returns raw PNG/JPEG container icon
  bytes before falling back to a 256x256 downscale.

### Performance, NUP Streaming & Host Memory

- **Balanced multi-game Windows PGO profile (`veshiru-windows.profdata`)**: replaced the single-game
  Ocarina of Time profile with a normalized multi-game LLVM 22 `clang-cl` profile spanning Switch 1
  and Switch 2 titles (`77,537` symbols, `23,103` hot functions), added `-DVESHIRU_PGO_GENERATE=<dir>`
  in CMake, and added `tools/windows/merge-pgo-profiles.ps1` for weighted multi-session retraining.
- **NUP streaming & 24+ GiB host RAM tuning**: increased NUP zstd decode chunking from 64 KiB to
  512 KiB, auto-scaled the default host-RAM NUP decompression cache to 1.5 GiB on systems with
  `>= 24 GiB` RAM (overridable via `VESHIRU_NUP_CACHE_MIB`), and deferred guest physical-memory
  zero-page sweeps during active gameplay when host RAM is abundant.

### Security, Updater, Migration & Diagnostics

- **Verified updates & build-tag tracking**: auto-detected `vX.Y.Z` tags in `GenerateSCMRev.cmake`
  when `VESHIRU_BUILD_TAG` is unset, passed `release_tag` into `VESHIRU_BUILD_TAG` on tagged CI
  releases, allowed `build-N` installations to upgrade cleanly to newer `vX.Y.Z` stable releases,
  enforced mandatory SHA-256 verification against `SHA256SUMS.txt` before extracting updates, and
  excluded `veshiru-updater.exe` from PGO runtime instrumentation.
- **Save transfer & profile migration safety**: guarded `MainWindow` configuration/migration/NUP
  actions while emulation is running, switched `ReadSymlinkTarget` on Windows to native
  `FSCTL_GET_REPARSE_POINT`, verified byte-level SHA-256 digests during **Link to Eglantine** save
  transfers (staging unlinks before removing junctions), and remapped imported `ShaderCacheV2`
  archives (`pipeline_v2.bin` / `<title_id>.vkch`) across profile migrations.
- **Console & log reliability**: added case-insensitive Windows/POSIX path and credential token
  redaction, periodic 1-second dirty flushing + crash-path flushing for `veshiru_log.txt`, `.log`
  export filter defaults in **Tools > Console**, startup version/GPU/VRAM logging, NCZ block-header
  decompression bounds checks, and pinned SHA-256 verification across CI tool/dependency downloads.

## [1.2.0] - 2026-11-16

### New blue Veshiru interface

- **Veshiru Blue** is the default interface for new and existing installations. It replaces the
  inherited pink accent with a deep-navy surface, an electric-blue primary accent and cyan
  highlights, and is applied consistently to the main window, menus, dialogs, game list,
  settings, the live console and the What's New view.
- The theme's navigation, checkbox, menu and radio assets were redrawn in the blue palette instead
  of being recoloured at runtime, so icons stay crisp at every Windows scaling level.
- Severity colours in the live console keep their own hue (warning amber, error red) rather than
  using the accent, so errors stay distinguishable from ordinary highlighted text.
- The older themes (Default, Dark, Midnight Blue and their colourful variants) remain available in
  **Configure > General > UI**. Veshiru Blue is selected automatically after the update.

### Windows build and packaging

- The CLI executable is now built and shipped as **`veshiru-cmd.exe`**; it was previously produced
  as `eden-cli.exe`, an inherited upstream name, even though the CMake target was already
  `veshiru-cmd`. The sound-room executable is `veshiru-room` for the same reason.
- The release workflow now builds from and publishes `main`. Its build trigger named branches that
  no longer exist, and the build-check workflow named a stale feature branch, so a stable release
  could not be produced from the default branch without a manual dispatch.
- The release job verifies `veshiru-cmd.exe` is present in the Windows package, and the release
  notes name Veshiru's own executables.
- Windows archives now ship a `SHA256SUMS.txt` covering every archive.
- Release notes generated by `tools/ci/release-notes.sh` describe Veshiru's Windows-only assets
  instead of the inherited Eglantine Linux/macOS tables.

### Updater

- A stable release (`vX.Y.Z`) can now be offered to an installed stable release. The update checker
  previously compared only `build-N` tags, so a tagged release was invisible to an installed 1.1.
  Build-number pre-releases and stable releases are still never offered across lines, versions are
  compared numerically (`1.10.0` is newer than `1.9.0`), and release candidates are never offered.

### Identity and data

- Log files are now written as `veshiru_log.txt` inside `%APPDATA%\veshiru\log`. Existing log
  files are left in place; nothing reads the old name automatically.
- Version, About dialog, CLI `--version`, archive metadata and release notes all report 1.2.0 from
  the single `VERSION` file.

### Added

- **Save transfer to Eglantine**: right-click a game and choose **Link to Eglantine** to share
  save data between Veshiru and Eglantine (both emulators now reference the same save files).
  The transfer copies and verifies the save data before linking, keeps a timestamped
  `*.veshiru-backup-*` copy of the replaced saves instead of deleting them, and every failure
  is shown to the user with the exact step and error instead of failing silently. Portable
  Eglantine installations are supported via folder selection; the legacy `eden` data folder
  used by Eglantine build 17 is detected automatically.

### Changed

- **Console appearance**: the in-app console now uses a dark background with larger, bright
  high-contrast text (similar to Ryubing's console), making log output much easier to read.
- "Link to Ryujinx" has been removed and replaced by "Link to Eglantine".

### Fixed

- Save transfer no longer fails silently: filesystem errors, missing saves and link failures
  are now reported with a visible message and written to the log.
- Windows junction creation no longer shells out to `cmd /c mklink /J`; it uses a native
  `FSCTL_SET_REPARSE_POINT` call, which is reliable inside a GUI application.
- Windows junction detection now uses the reparse point attribute, so existing linked saves
  are recognised correctly (boost reports junctions as ordinary directories).
- The console no longer shows a Critical "assert" (and no soft assert fires) the first time a
  Switch 2 title calls an unimplemented `nx2` service command that Veshiru auto-stubs; it is
  logged as a warning with the usual report file instead.

### Known limitations

- Windows builds and the Windows-only test suite in this change were not executed in the
  environment that prepared it: it has no Windows toolchain, Qt 6 or Vulkan SDK. The changes are
  limited to the release scripts, the interface stylesheet and assets, the updater and the log
  filename; the unit tests added for the updater were compiled and run standalone, not through the
  project's test target.
- No gameplay testing was performed for this release.

## [1.1.0] - 2026-11-13

### Performance

- General FPS performance refinements.
- Improved frame pacing and gameplay consistency.
- Ongoing CPU and GPU overhead optimisations.
- Smoother performance in demanding gameplay scenarios.
- General responsiveness improvements.

### Stability

- General stability refinements.
- Improved reliability during extended gameplay sessions.
- Minor fixes and internal optimisations.

### Compatibility

- Continued refinement of game compatibility.
- General improvements to rendering and emulation behaviour.

### Notes

- Actual FPS improvements vary depending on hardware, graphics drivers, emulator settings and
  individual games. Performance gains are not guaranteed across all titles.
- Veshiru is now a Windows-exclusive emulator: Linux and macOS packages are no longer built or
  published, and the documentation and CI reflect Windows-only support.
- New wave-style application icon.

## [0.1.0]

- Initial release candidate
