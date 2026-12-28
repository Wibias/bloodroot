# Changelog

## 0.15.1 - 2026-12-28

### Changed

- **Blood 0.0.25 toolchain.** The project manifest now pins Blood 0.0.25 instead of 0.0.23, the package lock resolves the Blood packages against `v0.0.25` (including the updated `ui` transitive `color` and `gpu` packages), and both Windows workflows verify the 0.0.25 archive checksum. This patch release has no API changes; it brings faster cold checks and batched layout/header queries, the `view_escapes` loop-body temporary fix, test-capability derive handling and the LLVM/ThinLTO cold trap-section fix used by our `--lto full` release builds.
- **Ownership fix exposed by 0.0.25.** `Session.prune_findings_after_trash` now clones the non-`Copy` `Fix` value before moving it into the rebuilt `Finding`; Blood 0.0.25 correctly rejected the previous copy from the loop-borrowed finding.
- **Documentation and release metadata.** Version 0.15.1, Blood 0.0.25 references in the README and build requirements, and the HTTP API example service version.

### Verified

- `blood pkg update`, `blood pkg fetch` (12 verified dependencies), `blood check src`, `blood lint src` (exit 0; existing advice remains), `blood test` (72/72), `node scripts/sync-version.mjs --check` (0.15.1), `python scripts/embed-model.py --check`, release build with `--release --opt z --lto full`, explorer hook DLL build, `postbuild.py`, `postbuild.py --check`, and `dist\bloodroot.exe --version` / `index --help` pass on Windows with Blood 0.0.25.

## 0.15.0 - 2026-12-27

### Changed

- **Editorial, unboxed visual system.** Dark mode is now a warm oxblood-on-charcoal surface with a subtle vertical backdrop gradient; light mode is warm parchment instead of neutral white. The Dashboard no longer uses hero, stat, folder or storage cards, and the Settings overlay no longer stacks boxed setting cards: open columns, typographic hierarchy, top and bottom hairlines, left accent rails and generous spacing organise the content. Findings uses a flat list and an unframed detail column instead of rounded tiles and a boxed detail card. Collector and Findings empty states use a short accent rule, display title and prose instead of an illustration inside a container. Index results are open rows with hairlines; only the search input and genuine primary calls to action keep a solid control surface.
- **Quiet controls and underline tabs.** Secondary and outline buttons are now text actions with hover feedback instead of resting button boxes. Orbit/Outline and the Findings safety filters use underline tabs; Dashboard stat actions and Settings toggles use inline accent text controls. The dark-mode palette warms lines, panels, secondary text and crimson accents; the light palette uses warm paper, ink and burgundy with the same contrast roles.
- **Two-voice typography.** Page headings, panel titles, empty-state titles and explanatory prose now use the proportional system UI face (Segoe UI Semibold/Regular), while functional labels, numeric values, tables, paths, findings rows, sidebar and data remain Cascadia Mono/Consolas. Paragraph wrapping measures against the display face so prose wraps cleanly without clipping.
- **Complete toolbar glyph coverage.** Sun/Moon theme switch, sidebar toggle and folder-picker controls now use Blood-drawn vectors from the unified sidebar icon set; no toolbar action falls back to a generic bullet. Single-finding detail shows the finding location path directly instead of decorative 3D stack artwork.
- **Documentation and release metadata.** Version 0.15.0, refreshed README screenshots (Dashboard, Orbit/Sunburst, Blocks 3D, Treemap, Settings) from a synthetic demo scan, updated theme and Dashboard descriptions, and the HTTP API example service version.

### Verified

- `blood check src`, `blood lint src` (no advice in the changed files), `blood test` (72/72), `node scripts/sync-version.mjs --check` (0.15.0), `python scripts/embed-model.py --check`, release build, `postbuild.py` and `postbuild.py --check` pass.
- Rendered the 1240×800 dark candidate for Dashboard, Settings, Findings, Index search, Collector empty state, Orbit/Sunburst, Outline, Blocks 3D and Treemap; light Dashboard and Findings; the live scanning view; and Dashboard at the 860×560 minimum window. Observed flat open surfaces without card stacks, underline tabs, legible display headings with mono data, vector toolbar icons, clean wrapping in Display prose, and no clipped or overlapping labels at the captured sizes.

## 0.14.0 - 2026-12-27

### Added

- **Animated elevated MFT scan progress.** The hidden MFT helper reports its current pass (reading the MFT and spilling file entries, replaying those entries, building the folder tree, finishing the snapshot), record progress, file/byte counts and percentage through a progress file. The non-elevated window polls it asynchronously and shows a live crimson root-network animation with an orbiting pulse, progress arc and travelling nodes while the helper works. The scan stage reserves separate columns: the readable title, live phase, percentage and helper/cancel hints stay on the left, while the animation stays inside its own canvas on the right. The footer meter and its duplicate phase line are hidden while this stage is visible so the stage owns the full scan height; they return once the live chart replaces it. The layout scales down to the minimum supported window without roots crossing text. Cancelling still stops only the window scan.
- **Single-read MFT scan.** A full-drive or folder MFT scan now reads the raw `$MFT` once. The directory pass also emits file names; compact packed file entries go to an auto-deleted temporary spill beside the snapshot temp files and are replayed into the tree writer after directory nodes exist. If the spill cannot be created, written or replayed before any file is attached, the proven two-pass MFT reader takes over. MFT reads use 16 MiB windows instead of 4 MiB and set `FILE_FLAG_SEQUENTIAL_SCAN`. Progress phases were rebalanced for the single pass (reading/spilling to 82 %, replaying to 93 %, tree build to 96 %, snapshot finish to 100 %) and phase 1 now reads “Reading the NTFS Master File Table…”.
- **Lower-memory MFT scans and scan playback.** The tree writer no longer keeps the whole sparse max-size node table mapped: it maps four bounded 3.5 MiB node windows (about 14 MiB total) and streams nodes window by window into the final snapshot. The MFT scanner drops its large `edges`, `head`, `tail`, `dir_parent` and `node_sizes` arrays in favour of direct child counts and compact `uint32` child lists plus `uint64` size lists, shrinks the directory array to its exact size, and releases names and lookup tables before building child lists. After findings, restore or CLI folder counting, clean file-backed snapshot pages are returned to Windows standby cache instead of staying resident; a full scan now settles around 41–49 MB active app memory instead of 420–463 MB while the scanner helper peaks at 103–160 MB instead of 491–833 MB.
- **Consistent vector sidebar icons.** Workspace and Locations rows now use one custom Blood-drawn icon set instead of the partial system-symbol fallback that turned some entries into bullets and left others as folder glyphs. Explore, Findings, Collector, Index search, All disks, Home, the volume selector and Open folder get consistent line icons. Known location names map to distinct icons for Desktop, Documents, Downloads, Music, Pictures, Videos/Movies, Projects/Work/Code and Library (including German folder names such as Dokumente, Musik and Bilder); any other folder uses the folder icon. Subtle dividers separate the brand header and the Locations group.

### Changed

- Version 0.14.0. README current-release references, refreshed dashboard screenshot, sidebar description, the new 0.14.0 scan speed/memory benchmark and the updated elevated-MFT notes match this release; the animated scan changelog entry lives in 0.14.0 rather than the already-published 0.13.0 section.
- Trade-offs documented for the faster, leaner scanner: the compact spill temporarily used up to 490.8 MB on `D:\` (1.86 TB, 8.7M nodes) and 308.2 MB on `C:\` (930 GB, 5.2M nodes) and is deleted automatically on close or process exit. Clean mapped snapshot pages returned by the working-set trim stay available as reclaimable standby file cache and fault back in on demand.

### Verified

- `blood check src`, `blood lint src` (no advice in the changed files; older suggestions remain elsewhere), `blood test` (72/72, including the MFT-stage layout bounds test and the sidebar location-icon mapping test), `node scripts/sync-version.mjs --check` (0.14.0), `python scripts/embed-model.py --check`, release build, `postbuild.py` and `postbuild.py --check` pass.
- The synthetic MFT harness passes on the single-pass scanner and with spill creation forcibly disabled (two-pass fallback). A real folder MFT scan of `src` matches the Walk scan digest exactly; the MFT snapshot digest of a fixture with subdirectories, Unicode names, an empty file and a hard link matches the previous two-pass scanner digest. The live elevated scan was also exercised on `C:\` and `D:\` through the rebuilt helper; child counts and byte totals remained consistent apart from live OS file churn.
- Peak/working-set and timing runs on Windows 11 x64 (16 logical CPUs), elevated CLI `scan <drive> --json --depth 0 --top 1`, one warm-up then three interleaved runs: on `C:\`, 0.14.0 before the optimization measured 14.64 s and 476.0 MB peak working set, and the final build measured 10.10 s and 104.0 MB (−31 % time, −78 % peak memory; same 751,583 folders and only 1–3 files of live churn). On the real GUI scan probe, helper peak fell from 832.8 MB to 159.5 MB on `D:\` and from 490.7 MB to 103.0 MB on `C:\`; the main app's findings/load peak fell from 463.0 MB to 125.3 MB on `D:\` and from 420.6 MB to 196.6 MB on `C:\`, settling at 40.6 MB and 48.5 MB after the clean-page trim. `D:\` had concurrent background writes during the run, so only its memory numbers are quoted. The pure speed-only intermediate reached 9.13 s on `C:\` but still peaked at 489 MB; the shipped balance trades about 1 s for roughly 385 MB lower peak memory.
- Captured the real elevated MFT helper running on `C:\` through the rebuilt GUI: stage text, percentage and hints remain unobstructed from 0 % through the 100 % finishing phase, the animation stays in its column, and the redundant bottom footer stays hidden until the live chart returns. Captured the rebuilt sidebar against a synthetic folder fixture at 1240×800 and at the 860×560 minimum window; the refreshed dashboard screenshot was verified after restoring a saved scan.

## 0.13.0 - 2026-12-27

### Added

- **In-app update check and installer.** About 2.5 s after the window opens Bloodroot starts a non-blocking, hidden GitHub release check and shows a notification when a newer version exists. Settings then offers **Install Bloodroot X.Y.Z**, which downloads the official `Bloodroot-Setup-<version>.exe` asset and launches the Windows installer; **Check for updates** is always available.
- **Local Index HTTP API.** The Index service now serves a read-only, loopback-only JSON API on `127.0.0.1:17890` (`GET /search?q=...&limit=200&drive=C:`, `GET /status`, `GET /health`); override the port with `bloodroot index serve --http-port N`. Documentation is in `docs/HTTP_API.md`.
- **Real Windows service.** `index service install` now registers and starts a real Windows service `BloodrootIndex` (auto-start, LocalSystem) through the Windows Service Control Manager, hosting the existing `index serve --all` process; uninstall/start/stop/status use the SCM instead of a per-user scheduled task.
- **Folder indexes for non-NTFS and network paths.** `bloodroot index folder add PATH` / `remove PATH` / `list` manage a machine-wide list under `%ProgramData%\Bloodroot\index-folders`. The service builds each folder as a read-only walk snapshot and refreshes configured folder snapshots about every minute; arbitrary roots get stable hashed `.bri` names so they cannot collide with drive indexes.

## 0.12.0 - 2026-12-27

### Added

- **MFT scans for arbitrary NTFS folders.** `bloodroot scan PATH --mft` in an elevated process resolves `PATH` component by component through the MFT directory table (case-insensitive, including non-ASCII names) and builds only that subtree's snapshot. It is opt-in because the whole drive MFT is read even for a small folder; a non-elevated CLI falls back to the parallel Walk reader.
- **Automatic UAC elevation for drive-root GUI scans.** When the normal window scans a local NTFS drive root without elevation, the worker launches a hidden elevated helper (`--mft-helper ROOT SAVE_DIR`) through ShellExecuteEx `runas`. The helper writes the normal disk-backed snapshot, the original window loads it and computes findings. Cancelling or failing the prompt falls back to the parallel Walk scanner.
- **One-click Index activation.** **Index search** and the **Dashboard** now start **Bloodroot Index** directly (same single UAC prompt and service setup as Settings). The feature remains opt-in and never starts silently; an already-enabled but offline service still links to Settings for repair.
- **Folder MFT scan setting.** Settings now has a per-user **Folder MFT scan** switch. When enabled, local NTFS subfolders also scan through the direct MFT reader (using the hidden elevated helper with one UAC prompt when needed); when off, subfolders keep the fast parallel Walk path. Drive roots always use MFT.
- **Everything-style query filters.** Added `parent:`/`infolder:`, `depth:`, `empty:`, `startwith:`/`sw:`, `endwith:`/`ew:`, `wfn:`/`wholefilename:` and the `dm:` alias for `modified:`.
- **Larger result list and Copy paths.** Index search now returns up to 2000 hits instead of 500 and adds a **Copy paths** action for the current hit list.
- **Allocated-size Outline view.** Outline's Share column header now toggles to an **Allocated** column showing cluster-rounded allocated bytes (files, folders and totals). New snapshots record allocated bytes without changing the snapshot version; older snapshots show “–” until rescanned. The value is an estimate and does not model NTFS compression, sparse files or clones.

### Changed

- Version 0.12.0. README documents the new drive-root elevation flow, arbitrary-folder `--mft` opt-in and one-click Index activation.

### Verified

- `blood check src`, `blood lint src` (only the existing `github_at` advice), `blood test` (70/70, including the extended query filters), `node scripts/sync-version.mjs --check` (0.12.0), release build/postbuild and `postbuild.py --check` pass.
- Elevated MFT subtree scan of `D:\codex-worktrees\bloodroot-ui-fixes\src` returned the exact same result as the non-elevated Walk scan: 1,529,271 bytes, 84 files, 0 folders, 0 errors. The elevated `--mft-helper` run on the same folder exited 0 and wrote a 195 KB snapshot; on `D:\` it wrote a 679,562,350-byte snapshot in about 11.9 s.
- End-to-end GUI test with an isolated state directory: a non-elevated window scanning `D:\` raised UAC, ran the hidden elevated helper, and produced `last-scan.bin` (679,562,350 bytes) for the normal window to load.
- Non-elevated `scan PATH --mft` falls back to Walk and still returns the same totals.

## 0.11.1 - 2026-12-26

### Fixed

- **Bloodroot Index could not be enabled from Settings.** The hidden
  `schtasks.exe` calls passed verbs without the leading slash (`Create`,
  `Run`, `End`, `Delete`, `Query`), so Windows rejected the elevated
  task setup with `Invalid argument/option` after the UAC prompt, and status
  queries always reported “not installed”. All service actions now use
  `/Create`, `/Run`, `/End`, `/Delete` and `/Query`; an install whose
  start step fails removes the half-created task again.
- **Index Settings feedback.** The service helper writes a completion record
  with action, status and error message. Settings now moves from “Starting…”
  to the actual outcome, reports cancellation or task errors immediately, and
  no longer relies on a 30 s silent timeout to show failure.
- **Slow Explorer folder-size toggles.** Re-enabling the hook reloaded the
  Microsoft PDB symbols on every toggle. `bloodroot_explorer_prepare` now
  validates an existing `hook-config.bin` against the installed
  `windows.storage.dll` and returns immediately when it is current. First-time
  enable and Windows updates still download symbols once; later toggles are
  fast.
- **Explorer folder-size status text.** The Settings card now explains that the
  first enable can take a few seconds while Microsoft symbols download, and the
  status line reports that first-time setup or Explorer attachment in progress.
- **Index search results.** The Index page now requests up to 500 hits and
  virtualizes the list, adds **Path / Name / Size / Newest** sorting, and keeps
  up to six persistent per-user excluded folder trees (`index-excludes`) with
  an in-app folder picker and removable chips. Excluded paths are filtered
  before display and sorting; changing an exclusion reruns the active query.
- **Direct MFT Explore scan.** Scanning an NTFS drive root in an elevated
  process now builds the Explore snapshot directly from the MFT with two
  read-only passes: directory nodes are created parent-before-child, then files
  (including zero-byte extra hard-link names and one counted primary) are
  attached, directory sizes/items aggregate bottom-up and children are sorted
  by size. Subfolders, non-NTFS volumes, standard-user sessions and MFT open
  failures transparently use the existing Walk path. A synthetic MFT harness
  verified nested folders, hardlinks, orphan filtering, child order and totals.
- **MFT Explore tree kinds were inverted.** The direct MFT reader wrote
  directory nodes with tree kind 1 and file nodes with kind 0, but the tree
  store defines kind 0 as directory and kind 1 as file. A live elevated scan
  therefore showed folders as files and reported only one folder on a full
  drive. Both writer calls now match the Walk writer, and the harness checks
  node kinds explicitly.
- **MFT files with `$DATA` in extension records.** Files whose unnamed `$DATA`
  attribute lives in an extension record (for example `pagefile.sys` and
  System Volume Information files) fell back to the often-zero `$FILE_NAME`
  size. The parser now reads resident or non-resident `$ATTRIBUTE_LIST`
  data, fetches the referenced extension record and resolves the unnamed
  `$DATA` real size. A live probe on `C:\` recovered 186.8 GB of file sizes
  (primary bytes 627.56 → 814.41 GB), including `pagefile.sys` at
  49,724,448,768 bytes; `D:\` gained 4.09 GB.
- **Parallel Walk fallback.** The directory walk keeps its single tree writer,
  live-progress mutex and hardlink-seen set in deterministic order, but
  prefetches sibling child-directory listings through `std.tasks.par_map` when
  a directory has more than one child folder. Errors from prefetched listings
  still produce the same unreadable records and continue scanning the other
  branches.

### Build and performance

- **Release build size.** CI and release now build with
  `--release --opt z --lto full` instead of an unoptimized default build.
  Native C helpers compile with `-O2`.
  Together with the compressed path model, the postbuilt portable EXE
  shrank from 4,858,880 bytes to 2,976,256 bytes (about 38.8% smaller).
- **Compressed path model.** The 589,824 weight bytes (786,448 Base64
  characters in source) are stored as a 108,610-byte XPRESS stream in the
  native image and decompressed once on first classification.
  `WinModelSys` scores sparse feature indices directly into nine float32
  totals, removing per-feature Base64 decoding. The Blood source stays
  canonical; `scripts/embed-model.py --check` guards the packed data in CI
  and release.
- **Faster MFT parsing and Explore MFT passes.** MFT records now get
  update-sequence fixup in a stack buffer instead of a heap allocation per
  record, unused/extension records are rejected before the copy,
  `$DATA` and `$FILE_NAME` attributes are collected in one scan, ASCII names
  use a direct UTF-8 fast path, and the Explore directory/file passes consume
  kind-filtered MFT batches that stop on the first `$FILE_NAME` of the wrong
  kind. The volume handle is rewound between passes instead of reopened,
  raw MFT reads use 4 MiB windows instead of 1 MiB, and file-parent lookups
  use a hash map. A synthetic parser benchmark over 1024 mixed records
  measured about 1.9x faster unfiltered parsing and 2.9x faster two-pass
  filtered parsing with byte-identical output; this measures parser CPU, not
  a live elevated MFT wall-clock run.
- **Scan documentation and comparison.** README now documents the direct MFT
  Explore scan, its failure/fallback rules, the parallel Walk reader,
  verification limits, the measured WizTree 4.35 comparison, the implemented
  parser optimizations and remaining MFT headroom, plus the version/tag
  release workflow. The outdated test count was corrected to 69 and Explore
  scanning is no longer listed as a Settings toggle.

### Verified

- `blood check src`, `blood lint src` (only the existing `github_at`
  advice), `blood test` (69/69, including native-vs-Base64 classifier
  equivalence), `node scripts/sync-version.mjs --check`
  (0.11.1), Windows build/postbuild and `postbuild.py --check` pass.
- Non-elevated drive-root scan on `E:/` fell back to Walk and returned the
  same 3 files, 1 folder and 33,554,520 bytes as the pre-MFT binary. The
  synthetic MFT C harness passed nested-folder, hardlink, orphan and
  root-total assertions (4 files, 4 dirs, 35 bytes), including tree kinds,
  directory/file filtering and the single-open/rewind flow.
- Synthetic parser equivalence and CPU benchmark (old vs new, 1024 generated
  raw records covering ASCII and Unicode names, hard links, POSIX directory
  pairs, resident and non-resident `$DATA`, unused/extension/no-name records):
  unfiltered output was byte-identical, and old all-parse filtered to
  directories/files matched the new filtered passes exactly (171 dir
  entries, 684 file entries, matching hashes). 200 iterations took
  16.95 ms → 8.79 ms unfiltered and 34.45 ms → 11.81 ms for the two
  filtered passes (1.9x and 2.9x; parser CPU only, no disk I/O).
- Warm `scan C:\Program Files --json --depth 0 --top 1` comparison: sequential
  Walk took 3.08-3.59 s, parallel-prefetch Walk 2.26-2.73 s (about 25-30%
  faster) with identical 350,337 files, 35,718 folders, 91,411,135,514 bytes
  and 8 errors.
- Warm `scan C:\Program Files --json --depth 0 --top 1` produced identical
  results across both builds: 350,337 files, 35,718 folders, 91,411,135,514
  bytes, 8 errors, in about 2.9 s.
- Local 0.11.1 Walk comparison on `C:\Program Files` (3 runs after warm-up,
  5 ms RSS sampling): Bloodroot median 2.09 s and 43.4 MB peak working set;
  WizTree 4.35 non-admin folder export median 1.76 s and 214.3 MB. This is a
  folder Walk-vs-API comparison.
- Live elevated MFT benchmark (UAC-confirmed, 16 logical CPUs, 3 measured runs
  after warm-up, 5 ms RSS sampling, `bloodroot.exe scan <drive> --json --depth
  0 --top 1` vs WizTree 4.35 `/exportfolders=1 /exportfiles=0`):
  - `D:\` (1.86 TB NTFS, 8.75M nodes): Bloodroot median **9.59 s** (internal
    MFT scan 8.30 s), **814 MB** peak working set, 7,663,790 files /
    1,086,869 folders / 1,165.5 GB; WizTree median 13.21 s, 3,252 MB,
    7,716,236 files / 1,086,874 folders / 1,187.8 GB. Bloodroot about 1.38x
    faster at one quarter of the memory.
  - `C:\` (930 GB NTFS, 5.25M nodes): Bloodroot median **14.22 s** (internal
    MFT scan 13.14 s), **469 MB** peak, 4,500,228 files / 751,218 folders /
    804.3 GB; WizTree median **11.96 s**, 2,168 MB, 4,612,787 files /
    762,521 folders / 854.2 GB. WizTree about 1.19x faster; Bloodroot used
    about one fifth of the memory.
  - Totals differ by design: Bloodroot counts unique file bytes once (extra
    hard-link names are zero-byte nodes), skips NTFS metadata and
    orphan/unreachable records, and resolves attribute-list data extents.
    A raw MFT probe on `C:\` found 6,224 unreachable directories, 7,964
    orphan-parent file entries and 4,090 files under unreachable directories;
    `D:\` had none. `pagefile.sys` is reported at its real
    49,724,448,768 bytes.
- The Index exclusion parser/normalizer has a boundary test (sibling prefix
  `Private2` is not hidden by `Private`, drive-root exclusions work).
- Cached `explorer-column prepare` measured 1.10 s before the fast path and
  0.033 s after it; a second prepare in a fresh state directory measured
  0.016 s after the first cold setup.
- `schtasks` syntax check: the corrected `/Create` command reaches the
  expected permission check instead of failing with
  `Invalid argument/option - 'Create'`; the elevated UAC confirmation itself
  requires an interactive desktop and was not automated in this session.

## 0.11.0 - 2026-12-26

### Added

- **Collector deletion choreography.** Moving items to the Recycle Bin now plays
  a custom crimson animation: a rotating ember vortex with counter-rotating
  rings, orbiting droplets and a pulsing core; an ink-wave progress ribbon with
  a glowing advancing wavefront; a soft comet sweep and rising sparks on the
  active row; slow ambient embers in waiting rows; and green check halos as
  rows are released. The footer shows the running release count and percentage
  and holds the completed state briefly before showing the result notice.
- **In-app move confirmation.** **Move to Recycle Bin…** opens a Bloodroot
  confirmation sheet with item count, reclaimable size and a clear explanation
  that everything stays restorable in the Windows Recycle Bin. Cancel and
  confirm are ordinary UI actions and no PowerShell MessageBox is spawned.
- **Recorded demo.** `docs/bloodroot-collector-delete.mp4` (1240×800, 60 fps,
  5.4 s real-time take plus a labeled 0.5× replay) and its poster
  `docs/bloodroot-collector-delete.png` are linked from the README. The clip
  uses synthetic demo files only.

### Changed

- **Native Shell Recycle Bin moves.** The worker now calls
  `SHFileOperationW(FO_DELETE, FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT)`
  through `bloodroot_recycle_path` instead of starting PowerShell once per
  path. Deletion no longer stalls the UI thread, and closing or switching
  pages during a move stays responsive.
- **Paced progress.** The visible release count advances on a steady schedule
  across the 1.4 s choreography, capped by the worker's real completed count so
  slow or partially failing moves remain truthful. A 280 ms settle hold shows
  the full wave and completed rows before the page updates.
- **Incremental findings update.** After a move, Bloodroot prunes only the
  existing findings/nodes instead of rebuilding all findings on the UI thread,
  removing the post-deletion hang.

### Fixed

- **UI freeze while moving items to the Recycle Bin.** The move confirmation
  no longer blocks in a synchronous PowerShell call, and per-item moves run in
  the background without blocking the render loop.
- **Progress overlay layout.** The ambient ember layer is rendered inside the
  collector rows rather than as a layout child, so the animated footer stays
  visible during deletion.

### Verified

- `blood check src`, `blood lint src` (only the existing `github_at` advice),
  `blood test` (65/65), `node scripts/sync-version.mjs --check` (0.11.0),
  Windows build/postbuild and `postbuild.py --check` pass.
- Live run on a synthetic 8-item / 272 MB demo folder: all 8 items moved to the
  Windows Recycle Bin (confirmed in the bin and still restorable), Collector
  settled to the empty state with the result notice, Explore refreshed to the
  remaining items, and a thread-snapshot monitor observed no child process
  spawned by Bloodroot during the move.
- Frame-by-frame capture during deletion stayed responsive and animated
  smoothly; the README video was encoded from that capture at 60 fps H.264.

## 0.10.2 - 2026-12-26

### Fixed

- **Release EXE packaging.** The 0.10.1 release job ignored a failed Explorer
  hook build (VS 2026 STL rejects Clang 20) and then kept going after
  `postbuild.py` refused to finish. The published executable therefore stayed a
  console-subsystem binary without embedded icon or hook payload: starting it
  opened a console window and the title bar/taskbar icon was blank. The hook
  build now prefers MSVC `cl.exe` (with `clang-cl` fallback), and the CI/release
  workflows and `build-installer.ps1` fail immediately when the hook build,
  postbuild, or the new `postbuild.py --check` verification fails.
- **Postbuild verification.** `postbuild.py --check` verifies the Windows GUI
  subsystem, embedded group icon and embedded Explorer hook payload without
  launching the app; the installer script refuses to package an EXE that fails
  it.

### Verified

- `blood check src`, `blood lint src` (only the existing `github_at` advice),
  `blood test` (64/64), `node scripts/sync-version.mjs --check` (0.10.2),
  hook build with MSVC `cl.exe`, Windows build/postbuild and
  `postbuild.py --check` pass; the rebuilt executable reports `0.10.2`.
- `postbuild.py --check` rejects the broken installed 0.10.1 executable
  (console subsystem, no icon, no hook) and accepts the rebuilt 0.10.2 exe.

## 0.10.1 - 2026-12-26

### Fixed

- **No console or PowerShell flashes.** GUI helpers now run hidden: the
  PowerShell-backed folder picker, Recycle Bin actions and Explorer menu setup
  write a temporary UTF-8 script and use the new `CREATE_NO_WINDOW` captured
  runner, while `schtasks` task setup and Index maintenance children use a
  hidden waiting runner. Starting Bloodroot spawns no console helper, and
  enabling/disabling Bloodroot Index no longer flashes a console window.

### Verified

- `blood check src`, `blood lint src` (only the existing `github_at` advice),
  `blood test` (64/64), `node scripts/sync-version.mjs --check` (0.10.1),
  Windows build/postbuild and `bloodroot --version` pass.
- Process verification: the hidden `schtasks` runner returned the expected
  service status, the folder-picker PowerShell helper ran hidden without a
  visible console window, and starting the app spawned no child processes.

## 0.10.0 - 2026-12-26

### Added

- **Dashboard.** A new landing workspace (`Ctrl+1` and the first sidebar item)
  summarizes the current or saved scan: root, size, file count and scan state;
  safe reclaimable space and findings count; Collector items and reclaimable
  estimate; Index service state, indexed drives and file count; the five largest
  folders with share bars; drive usage for the first volumes; and quick actions
  for Explore, Rescan, Findings, Collector, Index search and All disks. Before
  any scan it offers Open folder, Scan Home Folder and per-disk Scan buttons.
- **Opt-in Bloodroot Index switch.** Settings now has a **Bloodroot Index**
  card with a Turn on / Turn off control and live status. Index is off by
  default: Bloodroot no longer starts the service silently from the Index
  search page or on demand. Turning it on runs the per-user logon-task install
  (one Windows elevation prompt) and starts the service; turning it off stops
  the service and removes the logon task. The Index page, its empty states and
  the Dashboard card now point to Settings while Index is off or offline.

### Changed

- **Refreshed identity and README.** A crimson blood drop feeding a connected
  root system on a deep oxblood tile replaces the sunburst app icon in
  `packaging/AppIcon.png` and `AppIcon.ico`. The same mark is embedded in the
  executable icon, shown in the title bar and taskbar, and drawn in the sidebar
  brand. The trunk, taproot and primaries form one seamless silhouette, and the
  two secondary roots fork directly off the primaries instead of meeting as
  separate strokes. The README is reorganized as a scannable overview with a
  contents list, at-a-glance table, quick start, workspace/projection tables
  and collapsible reference sections for detailed limits and Explorer notes.
  Fresh Dashboard, Orbit/Sunburst, Blocks 3D, Treemap and Settings screenshots
  use synthetic demo data.
- **Sorted Locations.** The sidebar no longer depends on raw scan order. When
  scanning a folder outside Home, the scan root is followed by its folders sorted
  A-Z (case-insensitive). When scanning Home or a drive above it, common folders
  (Desktop, Documents, Downloads, Music, Pictures, Videos, Projects, Work,
  Library, Movies) are listed first and sorted, then other non-hidden folders
  sorted A-Z. Up to six locations are shown.
- **Treemap and color consistency.** Treemap now uses the same 12-ink palette
  rotation as Sunburst and Blocks 3D at every nesting level instead of giving
  all children the parent's hue. Deeper nesting is exposed (up to six levels),
  header strips are darker, tiles have slightly more breathing room and
  rounded corners, and narrow labels use a smaller type size. This also fixes
  the flat single-color wash during scans. Chart layout now runs before the
  view cache is prepared, removing the stale "0 bytes"/blank labels on the
  first Treemap frame after switching projections.

### Verified

- `blood check src`, `blood lint src` (only the existing `github_at` advice),
  `blood test` (64/64), `node scripts/sync-version.mjs --check` (0.10.0),
  Windows build/postbuild and the hook build pass; `dist/bloodroot.exe
  --version` reports `bloodroot 0.10.0`.
- Rendered verification: the refreshed icon was inspected at 1024 px and at ICO
  sizes from 16 to 256 px; the rebuilt executable embedded the icon and hook
  DLL; the sidebar mark and refreshed Dashboard, Orbit/Sunburst, Blocks 3D,
  Treemap and Settings captures were inspected on the current build.
- Dashboard verification: saved-scan launch lands on the Dashboard; the
  no-scan start state, Review findings and Explore actions work; Locations show
  root, Archives, Documents, Downloads, Media, Projects in sorted order.
- Index/UI verification: Settings shows the Bloodroot Index card with Turn on,
  off-by-default status and elevation note; Index search and the Dashboard card
  expose the Settings path while Index is off or offline. The Windows UAC
  prompt itself remains a user confirmation and was not automated.
- Treemap verification: nested child hues, darker headers, deeper folder/file
  labels and immediate labels after switching projections were inspected.

## 0.9.0 - 2026-12-26

### Added

- **Opt-in Explorer folder sizes.** Settings now has an **Explorer folder
  sizes** toggle (off by default). It extracts an embedded per-user hook DLL,
  resolves Microsoft public symbols for the installed `windows.storage.dll`,
  and runs a hidden `bloodroot explorer-column watch` process that injects only
  into `explorer.exe`. Explorer's native **Size** column shows recursive folder
  sizes; calculation runs asynchronously with a bounded low-priority queue and
  cache, so Explorer's UI thread never waits for a recursive walk.
- **Per-user, reversible integration.** Enabling writes only an HKCU Run entry
  and files under `%LOCALAPPDATA%\Bloodroot`; disabling removes the Run entry,
  stops the watcher and disables the detours in running Explorer processes.
  The installer uninstaller calls the same cleanup. CLI:
  `bloodroot explorer-column enable|disable|status|watch`.
- **Symbol/build validation.** Before hooking, the DLL checks the loaded
  `windows.storage.dll` timestamp and image size against the generated config.
  A Windows update that changes the module refuses to hook until symbols are
  re-prepared instead of patching unknown code. Public PDB files are downloaded
  from `msdl.microsoft.com` on first enable and after Windows updates.

### Verified

- `blood check src`, `blood lint src` (only the existing `github_at` advice),
  `blood test` (63/63), version sync, Windows build/postbuild and the hook build
  pass.
- Live Windows 11 check: enabled and disabled from Bloodroot Settings; hook DLL
  loaded into existing and newly started Explorer processes; the native Size
  column showed test folders as 2.00 MB and 8.00 KB without restarting Explorer;
  after disabling and F5 the folder cells returned to blank and the HKCU Run
  entry and watcher were removed. Re-enabling in the same Explorer process
  restored the sizes.

## 0.8.0 - 2026-12-26

### Added

- **Index dates and age filters.** Index entries now carry the file modification
  time on both the NTFS MFT and directory-walk paths. Queries accept
  `modified:2025-01-01` (whole day), `modified:>=2025-01-01`,
  `modified:<2025-01-01`, and relative `age:>30d` (s/m/h/d/w units). Saved
  indexes use format v3; existing v2 indexes still load with unknown dates and
  are rewritten as v3 on the next build/update.
- **Saved Index searches.** The Index search workspace has a **Save search**
  button and a row of bookmark chips. Up to six queries are stored per user in
  `%LOCALAPPDATA%\Bloodroot\index-filters`; click a chip to apply it or its `×`
  to remove it.
- **Duplicate finder CLI.** `bloodroot duplicates [PATH] [--min-size N]
  [--top N] [--json]` groups byte-identical files by size, BLAKE3 fingerprint
  and full byte comparison, reporting wasted bytes per group. Empty files are
  skipped.
- **Full CSV export.** `bloodroot scan PATH --csv [--depth N]` writes one row
  per folder and file with path, kind, logical size, descendant file count and
  modification time. CSV fields containing commas, quotes or newlines are
  escaped per RFC 4180; default depth is the full scanned tree.

### Verified

- `blood check src`, `blood lint src` (only the existing `github_at` advice),
  `blood test` (63/63), version sync, Windows build/postbuild and the live CLI
  smoke tests for CSV export, duplicate detection and Index date/age queries
  pass. The remaining Windows Explorer limitations are documented below: there
  is no supported per-folder Explorer column hook or Explorer search-box
  replacement on Windows 11 without shipping a separate shell namespace/search
  extension.

## 0.7.2 - 2026-12-26

### Changed

- **One Orbit layout with the folder tree.** The separate old Orbit breakdown and
  Split layouts are unified into one Orbit view: the storage map sits beside the
  expandable folder tree, with the header offering just Orbit and Outline.
  Existing `split`/`orbit` preferences migrate to the unified Orbit selection.
- **Blocks 3D replaces Icicle.** Icicle's row bands were replaced by an extruded
  block view sized by folder share, with shaded top/front/side faces and labels.
- **Hierarchical Treemap.** Treemap now nests individual folders inside their
  parent colour, reserves header strips for folder names and sizes, keeps small
  folders visible inside larger colours, and folds only the tiny file tail into
  an aggregated remainder block.
- **Explorer context-menu opt-in.** Settings (gear in the top bar) can add or
  remove a per-user **Open in Bloodroot** entry for folders, drives and folder
  backgrounds. It writes only HKCU class entries and needs no administrator
  rights.
- **Faster Index metadata queries.** Plain name/extension filtering over the
  memory-mapped index avoids allocating a string per entry; extension filters
  use a tighter case-folded byte comparison.

### Fixed

- **Hover and idle CPU use.** Pointer tooltip messages no longer trigger a full
  window redraw on every mouse move, duplicate same-position move events are
  coalesced, unchanged Index status replies do not invalidate the window, and
  the UI loop is paced to avoid host-tick redraw storms.
- **Sunburst rendering cost.** Arc strokes that made the WARP renderer shade
  huge quadrant bounds were replaced with tightly bounded filled wedges using
  shared-edge coverage; mode switches now draw the final chart without the slow
  reveal sweep.
- **Saved scan startup.** The saved snapshot and findings are loaded in a
  background task while the window shows a responsive restore page instead of
  blocking the UI thread for roughly 0.5–1 s after the first frame.
- **Recycle Bin verification.** Every moved item is re-checked on disk after
  the shell helper reports success. Items still present stay in the tree,
  Findings and Collector instead of disappearing silently.
- **Index status consistency.** Stale “Index service is not running” errors are
  cleared once a status reply succeeds, so the top and bottom status text agree.

### Verified

- `blood check src`, `blood lint src`, `blood test` (58/58), the Windows build
  and postbuild icon step pass. Live checks covered the unified Orbit/Outline
  switch, Blocks 3D, hierarchical Treemap, the restore flow, the Settings panel
  and enabling/removing the HKCU Explorer context-menu entries.

## 0.7.1 - 2026-12-25

### Changed

- **Blood 0.0.23 toolchain.** `package.blood` now pins Blood 0.0.23; the
  Windows CI/release archives verify the 0.0.23 SHA-256
  (`5db3eb5c56217271f373b0000e5e6f8943a2eb22bf043af9d9da8aa95a2869dc`).
- **Updated Blood runtime packages.** `ui`, `abi`, `motion`, `walk` and `watch`
  are relocked to the v0.0.23 commit. Bloodroot now gets the matching UI fixes:
  focused text fields keep typing and editing keys ahead of global shortcuts
  (for example typing `/` in Index search no longer opens the search panel),
  tall single-line search fields stay centered and unwrapped, Windows wheel
  and pointer-leave tracking are synchronized, clickable rows honor pending
  focus and focus rings, page and empty-state titles are exposed as
  screen-reader headings through the new `describe_heading` API, and long
  search queries append in place instead of copying the whole field on every
  keystroke.
- **Correctness and caching.** The updated `motion` package resolves exact
  easing endpoints, and Blood 0.0.23 includes the compiler's codegen and
  correctness fixes. Builds use Blood's shared package/workspace cache instead
  of a checkout-local `.blood/` directory.

### Fixed

- **Instant reclaimable-space totals.** Collector and Findings estimates use
  the already scanned tree sizes instead of re-walking selected folders on the
  worker. The background survey and collector-estimate walks are gone, so
  `Calculating…` no longer blocks normal use and page switches do not compete
  with a full-disk re-walk.
- **Visible Recycle Bin progress.** Moving items reports the current item
  count, percentage and meter in Collector, and shows the same progress as a
  non-blocking status over other pages until the move finishes.
- **Safe closing while moving.** Closing the window during a Recycle Bin move
  now shows a warning dialog with the live count. `Keep moving` stays open,
  while `Close after this item` lets the current item finish safely and stops
  the worker before the next queued item instead of dragging every remaining
  move through shutdown.
- **Per-finding Collector actions.** Review-first findings and other
  collectable findings now have a visible `+`/`✓` toggle on every Findings row
  and in the inspector list, in addition to the detail-card button.
- **Clearer Orbit and Split views.** Orbit's breakdown now caches and paints
  the names and sizes of every visible row and derives the remainder from the
  folder total. Split reveals the largest branch as a nested folder tree, so
  it reads as a tree beside the map instead of repeating Orbit's flat list.

### Verified

- `blood pkg fetch`, `blood check src`, `blood lint src` (only the existing
  `github_at` advice), `blood test` (57/57), the Windows build/postbuild,
  `--version`, `index --help` and a JSON `scan` smoke test all pass with Blood
  0.0.23.

## 0.7.0 - 2026-12-25

### Changed

- **Compact, disk-backed scan trees.** The scanner writes fixed-size node
  records, child edges and UTF-8 names directly into a temporary v3 snapshot
  instead of building an 8-million-entry `Vec<Node>` in memory; finishing
  atomically replaces `last-scan.bin`. Reopening memory-maps the snapshot
  read-only and only remaps a private copy-on-write view when a Trash/edit
  operation changes the tree. Existing v1/v2 saved scans are streamed through
  the same writer once on first load, and malformed or failed migrations leave
  the old file untouched for a fresh scan.
- **Lightweight frame cache for the UI.** Pure draw callbacks no longer need to
  keep the full tree in memory or call host services. The interactive tick
  prefetches the small set of nodes referenced by the visible frame (outline
  rows, chart pieces, findings, places, hover/selection) and all draw helpers
  read that cache. Charts, findings breakdowns, Outline, Collector and search
  retain their behaviour and live updates.
- **Compact hard-link deduplication.** NTFS scans track seen file ids in a
  sparse paged bitset instead of an in-memory set of millions of 64-bit keys;
  non-NTFS volumes keep an exact open-addressing fallback. Hard-linked bytes
  are still counted exactly once.
- **Low-memory renderer by default.** The window now selects `ui`'s CPU
  rasterizer (WARP) unless hardware rendering is requested with
  `BLOODROOT_USE_GPU=1` (or `BLOOD_UI_FORCE_WARP=0`). On the development machine
  the D3D12 hardware path kept about 79 MB of GPU-driver allocations and a busy
  driver thread even in an empty window; WARP uses about 30 MB active private
  working set empty and about 42 MB with the full C: snapshot. The tradeoff is
  higher CPU use during hover/animation; hardware D3D12 remains an opt-in.
- **Measured memory on a full C: snapshot.** On the 8,646,120-node saved scan
  (592 MB v2 migrated to 688 MB v3), the default WARP window used about 42 MB
  active private working set (about 106 MB private bytes) with the snapshot
  memory-mapped read-only. The hardware-D3D12 opt-in used about 116–124 MB
  active private working set (empty baseline ~109–113 MB). Before the compact
  tree the restored window used about 1.8 GB; tree-specific overhead is now
  only a few megabytes. Opening took about 1–2 s and closing the hardware
  restored scan measured 42 ms.

### Added

- A disk-tree regression test covers streaming a scan into `last-scan.bin`,
  reopening it, removing multiple collected paths and verifying that the
  saved snapshot stays unchanged. The suite now has 56 tests.


## 0.6.0 - 2026-12-25

### Added

- **Windows installer.** `Bloodroot-Setup-<version>.exe` is built with the
  pinned Inno Setup 6.7.3 compiler (`packaging/bloodroot.iss`,
  `scripts/build-installer.ps1`) and attached to releases next to the raw
  `bloodroot.exe`. It installs per user with Start Menu shortcuts, an optional
  desktop shortcut, Add/Remove Programs registration and an uninstaller; the
  SHA-256 of the Inno Setup installer is verified in CI.
- **Findings location breakdown.** Grouped findings show the five largest
  locations with their sizes and paths plus the combined count/size of the
  remaining locations, and each row opens that location. The main action is
  labelled **Largest** so a grouped total (for example several Python virtual
  environments) cannot be mistaken for the size of its first folder.

### Fixed

- **Scanning continues in the background.** Switching to Index search keeps
  the scan running and shows a live `Scanning NN%` shortcut in the top bar.
  Home, Open folder, drive cards and All disks no longer cancel a running scan:
  a new location is queued and starts after the current scan; only the explicit
  **Cancel** button stops it.
- **Fast closing and tab switching.** Whole-tree cleanup estimates/surveys and
  index pipe reads are now cancellable, saved-scan serialization moved from the
  UI thread to the scanner worker with preallocation and cancellation checks,
  and the index client wakes within 40 ms on shutdown. Closing a window while
  scanning a large tree was measured at **191 ms** instead of waiting seconds.
- **Light index service.** Ready drives are memory-mapped on demand for each
  search (`search_mapped`); the service no longer loads gigabytes of parsed
  `.bri` data into its heap at startup. Metadata is read from the file header,
  and builds/USN updates run as short-lived children of the same executable, so
  startup is immediate and steady service memory stays low. Mapped indexes use
  the existing BRIX v2 format unchanged.
- Scanner worker saves the finished scan itself (with cancellation) instead of
  blocking the window after a scan; closing during a save aborts between chunks.

### Changed

- `scripts/sync-version.mjs` keeps `package.blood`, `src/version.blood` and
  `SERVICE_VERSION` at 0.6.0; CI/release build the installer and upload the
  `bloodroot-setup-windows-x64` artifact.


## 0.5.0 - 2026-12-25

### Changed

- **One executable for app and index.** The Index CLI, query engine, NTFS/USN
  readers, background service and autostart helpers are now compiled into
  `bloodroot.exe` (sources live in `src/index_*.blood` and `native/` next to the
  app scanner). Releases publish only `bloodroot.exe`; `bloodroot-index.exe` is
  no longer built or shipped.
- Index commands use the documented `bloodroot index <command>` spelling
  (`build`, `search`, `update`, `watch`, `info`, `verify`, `serve`, `status`,
  `service`). The previous top-level spellings (`bloodroot build`, `bloodroot
  search`, ...) keep working for compatibility.
- The window's auto-started service is the same `bloodroot.exe` re-launched as
  `bloodroot index serve --no-elevate --quiet`; UAC re-launches and the
  `BloodrootIndex` logon task likewise invoke `bloodroot.exe index ...`.
- The old separate `extensions/index` project and `bloodroot-index.exe` build
  artifacts are removed; its 26 tests now run in the main suite (55 total).

### Fixed

- Starting the Index search page no longer reports `Index service is not
  available. Build bloodroot-index.exe next to bloodroot.exe.`; the service is
  part of the same binary and failure to launch reports a single-exe hint
  (`Run bloodroot index serve in a terminal to check.`).


## 0.4.0 - 2026-12-25

### Added

- **Background index service.** `bloodroot-index.exe serve [--all] [--interval MS]`
  keeps one in-memory index per local drive, builds missing NTFS indexes from
  the MFT when elevated (USN journal updates every interval, automatic MFT
  rebuild on a stale journal), and falls back to directory-walk snapshots when
  unelevated or on non-NTFS drives. Queries travel as newline-delimited JSON
  over an owner-only local named pipe (`\\.\pipe\BloodrootIndex.v1`, remote
  clients rejected); no search spawns a process.
- **Autostart task.** `service install|uninstall|start|stop|status` manages a
  per-user `BloodrootIndex` logon task with highest privileges; install and
  uninstall self-elevate with a UAC prompt. `status` reports the running
  service and per-drive state, and `search --service` queries it from a CLI.
- **Bloodroot window integration.** New **Index search** workspace (sidebar
  and Ctrl+Shift+F) with a live search field, drive/service status, Rebuild
  button, result rows with Reveal in Explorer and Copy path. The window keeps
  one client thread and starts `bloodroot-index.exe serve` once on demand;
  status refreshes while drives are still indexing.
- **Multi-drive search.** One index per drive; `search QUERY` without a drive
  searches every saved index and merges sorted hits with their drive. The
  service searches all loaded drives in memory; `build --all`, `info` and
  `verify` accept multiple drives/indexes.
- **Query language.** Implicit AND, `OR`/`|`, parentheses, `-`/`!` negation,
  quoted values, globs (`*`, `?`), bounded regex `/pattern/flags`, and fields
  `name:`, `path:`, `ext:`, `type:file|dir`, `drive:`, `size:` comparisons
  (`>`, `>=`, `<`, `<=`, `=`, b/kb/mb/gb/tb) and `content:` substring/regex.
  Content search reads at most 2 MiB per file and 64 MiB per query.
- **Elevation helpers.** `build`/`update`/`watch` request UAC elevation for
  MFT/USN access, fall back to a directory-walk snapshot if elevation is
  cancelled or the volume is non-NTFS, and support `--no-elevate`/`--walk`.
- Extension tests for the query language, content/size/regex/path filters,
  multi-drive merging, the service JSON handler and local drive detection.

### Changed

- `scripts/sync-version.mjs` also keeps the extension's `SERVICE_VERSION` in
  step with the app version.
- README and `extensions/index/README.md` describe the service, autostart,
  multi-drive search, query language, elevation and current limits.

### Fixed

- The MFT record parser now recognises the on-disk `0x10000000` directory
  flag in `$FILE_NAME` attributes (as well as the Win32 `0x10` bit used by
  synthetic fixtures). A real elevated MFT build of `C:` previously reported
  folders as zero-byte files or lost them; it now reports files and folders
  separately (verified live: 7,296,384 files and 1,052,869 folders on the
  test machine's `C:`).
- USN updates request `USN_RECORD_V2` explicitly through
  `READ_USN_JOURNAL_DATA_V1` (newer Windows can return V4 records whose layout
  the V2 unpacker skipped) and mask the file reference to its 48-bit record
  number before `FSCTL_GET_NTFS_FILE_RECORD`.
- `serve` exits cleanly when the pipe already belongs to another running
  instance; `service install`/`start` stop an existing pipe service before
  starting the scheduled task.


## 0.3.1 - 2026-12-25

### Fixed

- Moving items to the Recycle Bin failed with "The selection has changed.
  Review it again." when the scan root was a drive root (`C:`, `D:`). The
  relative path of items below the first level was trimmed at the drive
  separator, so the path check never matched. Trash paths now handle drive
  roots with their trailing separator.
- The Collector ignored build findings (`node_modules`, Cargo `target`, web,
  Flutter, Java and Python caches) located inside linked Git worktrees because
  the review-only Linked Git worktrees bookmark covered the whole worktree
  folder. Worktree folders and their `.git` pointer stay review-only, while
  rebuildable artifacts inside them can be collected normally.
- "Show first" for Linked Git worktrees now reveals the largest worktree
  folder in its parent instead of entering the first folder in scan order
  (which could be a nearly empty worktree showing only its `.git` pointer),
  and grouped project findings now put their largest item first as well. The
  worktree finding explains that its size includes source files.

### Added

- File and folder last-modified dates from the same bulk directory listing.
  The Outline shows a `Modified` column when the table is wide enough, and
  the inspector, Item details panel and accessibility descriptions show the
  modified date for the selected item. `last-scan.bin` version 2 stores the
  timestamps; older saved scans still load and report "not recorded" until
  the next manual scan.
- The start page now mentions the optional `bloodroot-index.exe` extension
  and points to the README section that explains whether and how it works.

### Changed

- README and `extensions/index/README.md` now state plainly how the Index
  extension works, what requires elevation, and that the GUI does not read
  the `.bri` index yet.


## 0.3.0 - 2026-12-24

### Added

- Bloodroot Index extension, a separate Blood project in `extensions/index`
  (`package.blood`, `src/{main,sys,util,model,build,update,store,cli,commands,tests}.blood`,
  `native/{win_list.c,ntfs.h,ntfs_volume.c,ntfs_record.c,ntfs_usn.c}`): optional
  read-only NTFS index built from the Master File Table via Blood FFI with
  USN journal updates, sorted entries plus a UTF-8 name arena, instant
  case-insensitive search (`search`, `--json`), and `build`, `update`, `watch`,
  `info` and `verify` commands. It depends only on std and builds as its own
  executable, `bloodroot-index.exe`. The MFT path needs an elevated terminal;
  `--walk` builds the same index from the directory lister without elevation,
  and every record, attribute, data run and USN entry is bounds-checked before
  use. CI checks, tests, builds and releases the extension next to the app, so
  releases attach both raw (unarchived) executables.
- Every non-DOS `$FILE_NAME` of an MFT record is indexed: the primary name
  counts bytes once and extra hard-link names stay searchable with the real
  size. `verify` compares top-level index totals with a real directory walk
  and reports missing or mismatched entries.
- Five extension tests in `extensions/index/src/tests.blood`: MFT record
  parser on synthetic records (including hard-link names), directory-walk
  indexing and search filters, update merge for renamed/deleted/hard-linked
  records, name-arena compaction and top-level totals.

### Fixed

- The index heartbeat (`watch`) rebuilds from the MFT on a stale USN journal
  or a transient read error instead of stopping, and compacts the name arena
  after updates so a long-running watch keeps memory bounded.
- Index updates replace all names of a refreshed record and drop all names of
  deleted records; record refreshes use a 16 KiB buffer for multi-name records.

### Changed

- The Index lives in its own project folder `extensions/index` with its own
  `package.blood`, `src/`, `native/`, `README.md` and tests. The former
  `src/ntfs_index.blood`, `src/index_cli.blood`, `src/index_entry.blood`,
  `src/index_tests.blood` and `native/ntfs.c` were split by responsibility
  (ffi, model, build, update, store, cli, commands; volume, record, usn,
  lister). The app's `bloodroot search` shortcut was dropped; use
  `bloodroot-index.exe search`.
- App cleanup: `app.blood` was split into `app.blood` + `app_actions.blood`
  (action handler) and `view_window.blood` into `view_window.blood` +
  `view_toolbar.blood` (breadcrumbs, segments, heading).
- `scripts/sync-version.mjs` now also keeps `extensions/index/package.blood`
  in step with `package.json`, `package.blood` and `src/version.blood`.


## 0.2.0 - 2026-12-24

### Added

- Automatic build and release workflow. Every pull request and push builds
  `bloodroot.exe` as the `bloodroot-windows-x64` artifact; when the version in
  `package.blood` changes on `main`, the workflow creates the matching
  `v<version>` tag and a GitHub Release with the raw `bloodroot.exe` attached
  directly for download. The artifact is uploaded unarchived (`archive: false`),
  so no ZIP is involved.
- Saved scans. The last finished scan is stored in
  `%LOCALAPPDATA%\Bloodroot\last-scan.bin` and restored at launch; the disk is
  only walked again on a manual Scan, Rescan (Ctrl+R), Open folder or a `PATH`
  argument. The header and breakdown say when a restored scan is shown.
- Orbit breakdown column. Every child of the current folder gets a named row
  with its colour swatch, size, share, bar and percentage, plus an aggregated
  "smaller items" row, so no slice on the ring is left without an assignment.
- Distinct chart inks. Branches rotate through a 12-colour palette and each
  child derives its hue from its parent and sibling slot, so large folders
  such as `Users` break into distinct colours instead of one monochrome wash;
  Outline rows, the inspector preview and the colour-picker glyph share them.
- Crimson sunburst wordmark in the sidebar, plus an embedded application icon
  (`packaging/AppIcon.ico`, 16-256 px) used by File Explorer, the title bar and
  the taskbar.
- Windows bulk scanner via Blood FFI (`native/win_list.c`, `src/win_list.blood`).
  One `FILE_ID_BOTH_DIR_INFO` listing per folder returns names, sizes, file ids
  and reparse tags without opening every file for a stat; hard links are
  deduplicated by file id. Measured 5-14x faster: `.codex` (70k files) went
  from 4.8-7.6 s to 0.8-1.2 s, `Programs` (26k files) from 1.7-3.2 s to
  0.22 s. Finding estimates use the same listing.
- Real volume usage on the start page cards and the sidebar meter via
  `GetDiskFreeSpaceExW` instead of "0 bytes available".
- Advanced CodeQL analysis for Python and JavaScript/TypeScript and Dependabot
  updates for pinned GitHub Actions.

### Fixed

- Pressing Scan on a drive root (for example `C:`) opened an empty view
  ("0 files, 0 bytes, Scanned in 31 ms") instead of scanning. `absolute_folder`
  ran the POSIX path normalizer, which turned `C:/` into the drive-relative
  `C:`; drive roots now keep their separator.

### Changed

- Replaced the manual `Build Windows exe` workflow with the automatic build
  and release workflow.
- The executable is linked as a Windows GUI program by
  `scripts/postbuild.py` (which also embeds the icon), so starting the app no
  longer opens a console window; CLI commands reattach to the parent terminal
  when needed. Builds now run `python scripts/postbuild.py dist/bloodroot.exe`
  after `blood build`.
- Hard links are deduplicated with the file id returned by the bulk listing
  instead of a separate `Stat.nlink` probe per file.
- Bumped Bloodroot to 0.2.0 after removing the legacy macOS tree and adding
  the CI hardening changes listed under 0.1.0.

## 0.1.0 - 2026-12-24

Initial Bloodroot release, built from Petal 0.7.0 and Leech for Windows.

### Added

- Native Windows GUI and recursive filesystem scanner using Blood's `ui` package.
- Live map, Orbit/Split/Outline layouts, search, Collector and Windows Recycle Bin flow.
- Leech-derived project build-cache detectors: web build caches, Flutter outputs,
  Java/Gradle/Maven build folders, Python virtual environments and caches, CMake
  build trees, CocoaPods dependencies and Terraform providers.
- Go build and module caches, Maven repository, Bun package cache and Dart pub
  cache cleanup findings.
- Read-only linked Git worktree review with local Git state, cached remote state,
  optional GitHub pull request lookup via `gh`, human summaries and JSON output.
- `bloodroot worktrees [PATH] [--json] [--online]` CLI command.
- Coupled worktree findings in the Findings workspace: Bloodroot shows the total
  size and copies per-repository `git worktree list` commands without offering
  removal.
- Tests for Windows paths, live snapshot accounting, hard-link deduplication,
  project classification, GitHub origin validation, PR parsing, linked-gitdir
  parsing and CLI argument handling.
- Blood visual language theme: near-black default dark theme with crimson
  accents, monospace Cascadia Mono/Consolas typography and restrained warm
  chart inks, plus a matching light paper theme.
- Second Blood design pass: official `ui.tokens` status hues, tighter
  `ui.kit`-style radii and hairline borders, tinted accent badges, red ink
  heading markers and a start-page underline.
- Bloodroot-specific crimson sunburst app icon and a Windows screenshot.

### Changed

- Root package now targets Windows x64 with Blood 0.0.22; the macOS/Petal
  sources, packaging scripts and tests are not included in this repository.
- Removed the legacy macOS source tree, Petal screenshots/video, historical
  Petal benchmark notes, the macOS APFS check and the `.icns` icon. Upstream
  attribution stays in `LICENSE` and `docs/UPSTREAM.md`.
- Hard links are detected with `Stat.nlink` and the complete Windows file
  identity from `Stat.file_id()`.
- Live progress now counts folders below `LIVE_DEPTH` once instead of twice.
- Singular wording for a one-project `node_modules` or Cargo finding.
- Hardened PowerShell dialog and Recycle Bin scripts by doubling every
  single-quote delimiter PowerShell accepts (ASCII plus U+2018-U+201B), blocking
  quote-smuggling injection through file names and dialog text.
- Hardened read-only Git worktree checks: user/system Git config is ignored,
  hooks, fsmonitor, LFS filters, gitProxy and external diff are disabled, and
  local change checks use `git diff-index` plus `git ls-files` plumbing that
  ignores submodules and pins attributes to the empty tree. Repositories that
  define filter drivers other than the neutralised lfs driver report local
  state as unknown instead of running them.
- Copied `git gc` and `git worktree list` commands now use PowerShell-safe
  single-quote doubling (ASCII plus U+2018-U+201B) and say to paste in
  PowerShell.
- Added CI hardening: a Build Windows exe workflow that uploads the executable
  artifact and attaches it to `v*` releases, advanced CodeQL analysis for
  Python and JavaScript/TypeScript, and Dependabot updates for pinned GitHub
  Actions.
- Replaced AppKit, Objective-C, Darwin and APFS platform modules with Windows
  filesystem, Recycle Bin and PowerShell-backed desktop adapter implementations.
- Recycle Bin moves use Windows PowerShell's Microsoft.VisualBasic file-system
  APIs without interpolating paths into shell commands.
- CI runs checks, VM tests and a native Windows build on `windows-latest` with
  the Blood archive checksum verified and checkout pinned to a commit SHA.

### Windows limits

- Sizes are logical file sizes, not allocated NTFS cluster bytes or clone-aware
  accounting.
- External-change watcher events do not yet refresh the in-memory tree; use
  Rescan.
- APFS snapshots, Full Disk Access and the macOS administrator helper are not
  part of the Windows build.

### Not yet merged from Leech

- Leech's animated 3D layered file-path cutaway.
- Leech's age/category range-filter panel and matching list.
