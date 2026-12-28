# Bloodroot

**See where every byte takes root.**

Bloodroot is a native Windows disk-space explorer written in [Blood](https://github.com/anomalyco/blood). It combines the live proportional map and cleanup workflow of [Petal](https://github.com/henrydennis/petal) with project-focused cleanup findings and read-only Git worktree review from [Leech](https://github.com/cyriltovena/leech). It is also a practical alternative to **WizTree** for MFT disk analysis and **Everything** for instant filename search. Current release line: **0.15.1**.

## Bloodroot vs WizTree vs Everything

| | **Bloodroot 0.15** | **WizTree 4.35** | **Everything** |
| --- | --- | --- | --- |
| Disk space analysis | MFT scan for NTFS drive roots and (opt-in) folders, parallel Walk fallback | MFT scan, folder scan via Windows API or optional MFT | Not a disk-usage/treemap tool |
| Visual exploration | Orbit, Sunburst, Blocks 3D, hierarchical Treemap, Outline with logical and allocated estimate | Treemap, file tree/list, top files | Flat result list |
| Cleanup workflow | Findings, Collector staging, animated Recycle Bin moves, verification | Deleting/explorer actions | Shell actions/minimal file ops |
| Instant search | Opt-in Index service, MFT+USN on NTFS, MFT/USN or walk snapshots, filters and regex | Built-in search in scan tree | Full MFT index, content/folder indexing, extensive query language |
| Options for other drives | Extra non-NTFS/network folder indexes, periodic snapshots | Non-NTFS drive scan | Folder indexes, extensive filters |
| Automation | CLI JSON, local pipe, loopback HTTP API, Windows service | CLI export | CLI, SDK, HTTP, ETP |
| Update | Background GitHub check, in-app Setup installer | Built-in updater | Built-in updater |
| Footprint / speed | ~3 MB portable EXE, low-memory native UI; 0.14.0 MFT scan on `C:\`: 10.1 s and 104 MB peak; earlier `D:\` live MFT test: 9.59 s vs WizTree 13.21 s, 814 MB vs 3.25 GB (0.11.1) | Fast MFT engine; higher memory on very large trees | Lightweight indexing service, different workload |

**Where Bloodroot wins:** one native ~3 MB binary combining disk treemap/3D exploration, cleanup, a fast MFT scanner, Index search, HTTP API and Windows service; the earlier live MFT benchmark on `D:\` was faster and used ~4× less peak memory than WizTree, and 0.14.0 cuts a `C:\` MFT CLI scan to 10.1 s at 104 MB peak while the GUI helper peaks at 103–160 MB and the idle app settles around 41–49 MB. **Where rivals still lead:** WizTree has exact NTFS allocated/cluster accounting and a longer-established MFT/UI feature set; Everything has a much larger query language, content/folder indexing and third-party SDK/API ecosystem. Bloodroot covers the core of both and is closing the remaining gaps release by release.

![Bloodroot Dashboard](docs/bloodroot-dashboard.png)

## Contents

- [At a glance](#at-a-glance)
- [Quick start](#quick-start)
- [Workspaces](#workspaces)
- [Views and map projections](#views-and-map-projections)
- [Explore scans: MFT and parallel Walk](#explore-scans-mft-and-parallel-walk)
- [Dashboard](#dashboard)
- [Cleanup workflow](#cleanup-workflow)
- [Bloodroot Index](#bloodroot-index)
- [Settings, Index and Explorer integration](#settings-and-explorer-integration)
- [Command line](#command-line)
- [Keyboard shortcuts](#keyboard-shortcuts)
- [Build and development](#build-and-development)
- [Limits and safety](#limits-and-safety)
- [Credits and license](#credits-and-license)

## At a glance

| | |
| --- | --- |
| Platform | Windows 10 or 11, x86-64 |
| Built with | Blood 0.0.25, native DirectComposition/D3D12 UI |
| Install | Per-user Setup EXE or portable `bloodroot.exe` (single file, Index included) |
| Search | Built-in Bloodroot Index: MFT + USN with elevation, or walk snapshots without |
| Explore scan | Direct read-only MFT on elevated NTFS drive roots; parallel Walk fallback elsewhere |
| Cleanup | Findings and Collector, confirmed moves to the Windows Recycle Bin with an animated deletion view |
| Explorer | Optional per-user context menu and opt-in folder-size column hook |
| Footprint | About 30 MB active private working set for an empty window on the WARP default; after a full scan and clean-page trim the main app settles around 41–49 MB and the scan helper peaks at 103 MB on `C:\` / 160 MB on `D:\` |
| Portable EXE | About 2.9 MB (release build, compressed path model) |
| Version | 0.15.1 |
| Updates | Background GitHub release check with one-click in-app Setup installer |

## Quick start

1. **Install** `Bloodroot-Setup-<version>.exe` from [GitHub Releases](https://github.com/Wibias/bloodroot/releases), or run the portable `bloodroot.exe`.
2. **Open Bloodroot.** The **Dashboard** appears. A saved scan loads without scanning the disk again.
3. **Scan** a disk from the Dashboard, choose **Scan Home Folder**, press **Ctrl+O**, or run `bloodroot.exe PATH`.
4. **Explore** the map in Orbit or switch to Outline for a dense table. Click a folder to drill in.
5. **Review** cleanup ideas in **Findings**, add what you want to **Collector**, then move it to the Recycle Bin after confirming.
6. **Search** every indexed drive from **Index search** (Ctrl+Shift+F) after turning on **Bloodroot Index** once — directly in **Index search**, on the **Dashboard**, or in **Settings**. It stays off and never starts itself until you opt in.

A fresh disk walk starts only on **Scan**, **Rescan** (Ctrl+R), **Open folder…**, or a `PATH` argument. Simply reopening the app or switching pages never rescans.

## Workspaces

| Workspace | Open with | What it does |
| --- | --- | --- |
| **Dashboard** | Ctrl+1 or sidebar | Overview of the current scan, cleanup totals, Index state, largest folders and drive usage. Also the start screen before the first scan. |
| **Explore** | Ctrl+2 (Orbit), Ctrl+3 (Outline) | Live proportional map plus folder tree, or a dense Outline table with inspector. |
| **Findings** | Sidebar | Cleanup suggestions grouped by project artifact or cache, filtered as All, Safe or Review. |
| **Collector** | Sidebar | Review staged paths and their reclaimable estimate, then move them to the Recycle Bin. |
| **Index search** | Ctrl+Shift+F or sidebar | Instant filename, path, size, date and content search across indexed drives. |
| **Settings** | Gear icon | Opt-in **Bloodroot Index**, Explorer context menu and Explorer folder sizes. Bloodroot Index can also be turned on directly from Index search or the Dashboard. |

The sidebar keeps the Bloodroot drop-and-roots mark above **Workspace** and **Locations**. Locations are ordered deliberately: the current scan root comes first, followed by its folders A–Z; when scanning Home, common folders (Desktop, Documents, Downloads, Music, Pictures, Videos, Projects, Work) come first, each group sorted A–Z. Workspace and Locations share one custom vector icon set drawn in Blood: Desktop, Documents, Downloads, Music, Pictures, Videos/Movies, Projects/Work/Code and Library get distinct icons, known localized folder names such as Dokumente, Musik and Bilder map to the same set, and every other folder uses the folder icon. All disks, Home, Open folder… and the volume selector use the same stroke weight, so no row falls back to a generic bullet. Switching pages or starting a new scan never interrupts a running scan. While a scan is active, the top bar shows **Scanning NN%** to return to progress.

The top bar holds history back/forward, breadcrumbs, **Scan details**, **Rescan**, **Search this scan**, **Settings** and the dark/light theme switch. The shell uses a warm oxblood-on-charcoal dark theme by default; a warm parchment light theme is one click away. Page titles, panel titles and explanatory prose use a proportional system display voice (Segoe UI Semibold/Regular) paired with Cascadia Mono/Consolas for labels, data, paths and tables. Surfaces are flat and editorial: hairline rules, whitespace and direct lists replace card and inbox boxes, secondary actions are quiet text controls, and only primary actions keep a solid crimson button.

## Views and map projections

**Orbit** is the main Explore layout: the proportional map sits beside the expandable folder tree and the selection bar. The heading offers **Orbit** and **Outline**, and **Color by** switches between folder hierarchy, file kind and cleanup safety. All three projections share the same 12-ink folder palette, including while a scan is still running: sibling folders rotate hues and deeper levels lighten slightly instead of collapsing into one flat wash.

**Outline** replaces the map with a dense table showing Name, Share and Size, plus a **Modified** date column when the window has room. Click the **Share / Allocated** column header to switch that column between share bars and cluster-rounded allocated bytes. Sorting, row expansion and the folder inspector remain available.

| Projection | Shortcut | Strength |
| --- | --- | --- |
| **Sunburst** | Ctrl+Alt+1 | Nested rings show the folder hierarchy at a glance. Filled wedges keep WARP rendering light and idle interaction CPU near zero. |
| **Blocks 3D** | Ctrl+Alt+2 | Extruded blocks sized by share, with shaded top, front and side faces. Replaces the old Icicle rows. |
| **Treemap** | Ctrl+Alt+3 | Folder tiles nest up to six levels inside their parents. Each child folder rotates to its own hue from the same 12-ink palette as Sunburst, darker header strips carry names and sizes, and only the tiny file tail folds into a remainder. |

![Orbit with Sunburst and the folder tree](docs/bloodroot-windows.png)

<details>
<summary>More screenshots: Blocks 3D, Treemap and Settings</summary>

![Blocks 3D projection](docs/bloodroot-blocks3d.png)

![Hierarchical Treemap projection](docs/bloodroot-treemap.png)

![Bloodroot Settings](docs/bloodroot-settings.png)

</details>

Screenshots use a synthetic demo folder, not personal files.

## Explore scans: MFT and parallel Walk

Every **Scan**, **Rescan**, **Open folder…**, `PATH` argument or `scan` command builds one disk-backed snapshot. Reopening the app, switching workspaces or changing projections reuses that snapshot without touching the disk again. Which reader fills it depends on the root and the process:

| Root and process | Reader | Notes |
| --- | --- | --- |
| Drive root (`C:`, `C:/`, `D:\`, …) on NTFS in the non-elevated GUI | Direct MFT scan via automatic UAC prompt | A hidden elevated helper (`--mft-helper`) runs the single-read MFT scan with its compact spill and writes the snapshot; cancelling UAC falls back to Walk |
| Drive root on NTFS in an elevated process or CLI | Direct MFT scan | One read-only pass over `$MFT` with an auto-deleted compact file-entry spill; no Win32 directory walk |
| Subfolder in the GUI, or any path without `--mft` | Parallel Walk fallback | Prefetches sibling child-directory listings; same tree writer and snapshot |
| Arbitrary NTFS folder with `bloodroot scan PATH --mft` in an elevated process | Direct MFT subtree scan | Resolves the folder through the MFT directory table and builds only that subtree |
| MFT failure after directory nodes were already written | Scan aborts | The partial tree is discarded instead of mixing MFT and Walk data |

The GUI now asks once for elevation when a local NTFS drive root is scanned, because that is where MFT scanning is worthwhile. Cancelling the prompt is safe and falls back to the parallel Walk reader. CLI `scan` never prompts for UAC; `--mft` only takes effect when the CLI process is already elevated. Subfolders keep the fast parallel Walk path by default because reading a whole drive MFT takes several seconds (about 4–10 s in the 0.14.0 runs) even for a tiny folder; `--mft` is the opt-in for huge folder scans.

While the hidden MFT helper runs, the scan view shows a dedicated progress stage. The left column carries the **Reading the NTFS Master File Table** title, the live helper phase (reading the MFT and compact spill, replaying file entries, building the folder tree or finishing the snapshot), the percentage and short helper/cancel hints. The right column holds the animated crimson root network with its pulse rings, progress arc, drifting nodes and travelling sparks. The two columns never overlap and the stage scales down to the minimum supported window; **Cancel** still stops the window scan. The stage owns the full height while it is visible, so the redundant footer meter and duplicate phase line are hidden. They return with the live chart once the scan has data to draw.

### Direct MFT scan

- **Read-only volume access.** The scanner opens `\\.\<Drive>:` with `GENERIC_READ`, asks NTFS for the `$MFT` data runs and reads 16 MiB windows straight from that stream with `FILE_FLAG_SEQUENTIAL_SCAN`. Nothing is written to the scanned volume; the snapshot lives under `%LOCALAPPDATA%\Bloodroot` (or in a temporary file for CLI scans). The hidden elevated GUI helper uses the same `--mft-helper ROOT SAVE_DIR` entry point and returns the finished snapshot to the normal window.
- **One raw MFT read plus compact spill.** The default path reads every in-use MFT record once. A single kind filter emits primary directory names plus all file hard-link names; directory records are sorted by record number and turn into parent-before-child directory nodes, while packed file entries (48-byte header + UTF-8 name) are appended to an auto-deleted temporary spill beside the snapshot temp files. Replaying the spill attaches files to their parent nodes, emits one counted primary name and zero-byte names for extra hard links, then aggregates directory sizes and item counts bottom-up. Children are sorted by size (node index breaks ties) before the writer finishes each directory. Parent directory lookups use an open-addressed hash map. Peak spill usage in the 0.14.0 runs was 490.8 MB on `D:\` and 308.2 MB on `C:\`; `FILE_FLAG_DELETE_ON_CLOSE` removes it after the scan or on process exit.
- **Two-pass fallback.** If the spill cannot be created, written or replayed cleanly before any file is attached, the scanner rewinds to the proven two-pass MFT reader: pass one consumes directory-only batches and pass two rewinds the volume for file-only batches. The two-pass path produces the same tree and remains the safety net.
- **Fast record parsing.** Unused and extension records are rejected before any copy. In-use records get their update-sequence fixup in a stack buffer with no per-record heap allocation, `$DATA` and `$FILE_NAME` attributes are collected in one scan, ASCII names bypass the wide-character API, and a kind-filtered parser exits as soon as the first `$FILE_NAME` reveals a record of the other kind. The single-pass filter emits only the primary directory name but keeps all file hard-link names.
- **Attribute lists and extension records.** When a file's unnamed `$DATA` lives in an extension record (for example `pagefile.sys` and System Volume Information files), the parser reads the resident or non-resident `$ATTRIBUTE_LIST`, fetches the referenced extension record and resolves the real data size instead of falling back to a zero `$FILE_NAME` size.
- **Scope and tree kinds.** Drive roots are always eligible. Arbitrary absolute NTFS folders are resolved component by component through the MFT directory table and scanned as a subtree when `--mft` is passed to an elevated CLI `scan` (case-insensitive in the path lookup, including non-ASCII names). Directory nodes use tree kind 0 and file nodes kind 1, matching the Walk writer. NTFS metadata records, orphan or unreachable records and directory entries outside the root are skipped; extra hard-link names are emitted as zero-byte nodes so every byte is counted once. Totals are logical file sizes, not cluster allocation.
- **Failure handling.** If the MFT cannot be opened or read before any tree nodes were created, the scan transparently falls back to Walk. A spill failure falls back to the two-pass MFT reader rather than to Walk, and an MFT failure after nodes were written discards the snapshot instead of combining two different tree sources.
- **Verification.** The synthetic MFT harness covers nested directories, hard links, orphan filtering, child ordering, directory/file filtering, tree kinds and totals; the scanner also has a unit test for drive-root detection. A synthetic parser benchmark over 1024 mixed raw records (200 iterations) measured about 1.9x faster unfiltered parsing and 2.9x faster two-pass filtered parsing than the previous parser (16.95 → 8.79 ms and 34.45 → 11.81 ms) with byte-identical output. The 0.14.0 harness passes both on the single-pass scanner and with spill creation forcibly disabled; a real folder MFT scan of `src` matches the Walk digest exactly, and a fixture with subdirectories, Unicode names, an empty file and a hard link keeps the previous MFT digest. The live elevated MFT path was verified on both `D:\` and `C:\` with a UAC-confirmed process; CI still runs only the synthetic harness and non-elevated Walk tests, so the elevated live scan remains a manual smoke check.

### 0.14.0 MFT speed and memory measurements

Measured on the same Windows 11 x64 machine (16 logical CPUs). The CLI rows are elevated `scan <drive> --json --depth 0 --top 1` runs after one warm-up, three runs per build with A/B order alternating; wall time is process start to exit and Working Set is sampled every 6 ms. The GUI rows come from a real non-elevated window that launches the elevated helper, then loads the saved snapshot and computes findings. `D:\` was receiving concurrent background writes during the final memory pass, so its time changed with the input and only its memory figures are quoted here.

| Measurement | Before these optimizations | 0.14.0 | Change |
| --- | --- | --- | --- |
| `C:\` CLI elevated MFT scan, median wall time (3 runs) | 14.64 s | **10.10 s** | **−31 %** |
| `C:\` CLI peak working set | 476.0 MB | **104.0 MB** | **−78 %** |
| `C:\` GUI MFT scan helper, peak working set | 490.7 MB | **103.0 MB** | **−79 %** |
| `D:\` GUI MFT scan helper, peak working set | 832.8 MB | **159.5 MB** | **−81 %** |
| Main app peak during findings/load, `C:\` | 420.6 MB | **196.6 MB** | **−53 %** |
| Main app peak during findings/load, `D:\` | 463.0 MB | **125.3 MB** | **−73 %** |
| Main app settled working set, `C:\` | 420.3 MB | **48.5 MB** | **−88 %** |
| Main app settled working set, `D:\` | 463.0 MB | **40.6 MB** | **−91 %** |

The `C:\` folder and file totals differ only by one to three files from live OS churn; the GUI memory figures are peak working-set observations from real scans, and `D:\` timing is omitted because concurrent background writes changed its input during the run. For the GUI rows the before build is the single-read speed intermediate with the old full-map writer, while the CLI before row is the starting two-pass build; both old builds stayed in the 0.42–0.83 GB working-set range. The memory reductions come from three changes: the tree writer maps nodes in four 3.5 MiB windows instead of mapping the 4.48 GB sparse maximum-size table, the MFT scanner replaces its large edge/size/directory-index arrays with compact per-node and per-child lists that are freed as soon as each stage ends, and clean file-backed snapshot pages are returned to Windows standby cache after findings, restore and CLI folder counting. Those trimmed pages stay reclaimable and fault back in on demand; the app settles at 40–49 MB active working set instead of holding 420–463 MB.

The pure speed-only intermediate (single-read MFT with the old full-map writer) reached 9.13 s at 489 MB peak on `C:\`. The shipped balance costs about 1 s versus that intermediate on this CLI run while removing roughly 385 MB of peak working set, and remains 31 % faster with 78 % less peak memory than the starting two-pass build. A deliberate trade-off remains the compact spill file: it temporarily used up to 490.8 MB on `D:\` and 308.2 MB on `C:\` and is automatically deleted when its handle closes, including on process exit. For a folder MFT scan on `src`, wall time dropped from 7.19 s to about 4–5 s while walking the whole drive MFT only once.

### Parallel Walk fallback

The Walk reader keeps one tree writer, the live-progress mutex and the hard-link seen set on the scanner thread, so saved snapshots and progress stay deterministic. When a directory has more than one child folder, sibling listings are prefetched through `std.tasks.par_map`; unreadable folders still produce the same error records and the other branches continue.

Measured on `C:\Program Files` (350,337 files, 35,718 folders, 91,411,135,514 bytes, 8 unreadable folders): sequential warm Walk took 3.08–3.59 s, parallel prefetch took 2.26–2.73 s in an earlier comparison, with identical results. The 0.11.1 release build measured 2.07–2.22 s on the same folder in the comparison below.

### Measured comparison with WizTree

Local warm benchmark on one Windows machine (2026-12-26), three measured runs after one warm-up each, process wall time from start to exit with RSS/peak working set sampled every 5 ms. Both tools scanned `C:\Program Files` without elevation:

| Tool | Mode | Median wall time | Peak working set | Reported result |
| --- | --- | --- | --- | --- |
| Bloodroot 0.11.1 | `scan "C:\Program Files" --json --depth 1 --top 5` (parallel Walk) | 2.09 s (2.07–2.22 s) | 43.4 MB | 350,337 files, 35,718 folders, 91,411,135,514 bytes, 8 unreadable folders |
| WizTree 4.35 | non-admin CLI export `/admin=0 /exportfolders=1 /exportfiles=0` | 1.76 s (1.71–1.84 s) | 214.3 MB | 350,357 files, 35,732 folders, 92,246,300,567 bytes |

This is a Walk-vs-API folder comparison, not an MFT-vs-MFT whole-drive race: WizTree's optional MFT folder scan is off by default and its non-admin folder export uses the Windows API path, while Bloodroot's MFT reader only activates for an elevated drive-root scan. Counts differ slightly because the tools treat inaccessible folders, reparse points and protected content differently. In this run WizTree finished about 0.33 s sooner while Bloodroot used roughly one fifth of the peak memory.

#### Earlier elevated MFT live comparison (0.11.1 baseline: D:\ and C:\)

Real elevated runs on one Windows 11 machine (2026-12-27, 16 logical CPUs), three measured runs after one warm-up each, RSS/peak working set sampled every 5 ms. WizTree 4.35 ran in the same elevated token with `/exportfolders=1 /exportfiles=0` (CSV export included); Bloodroot 0.11.1 ran `scan <drive> --json --depth 0 --top 1`. The internal MFT time comes from a temporary diagnostic build and excludes CLI JSON formatting. These WizTree numbers are kept as the earlier reference point; WizTree was not re-run for the 0.14.0 measurements above.

| Drive | Tool | Median wall time | Median internal MFT | Peak working set | Reported result |
| --- | --- | --- | --- | --- | --- |
| `D:\` (1.86 TB NTFS, 8.75M nodes) | Bloodroot 0.11.1 MFT | **9.59 s** (9.53–9.66 s) | 8.30 s | **814 MB** | 7,663,790 files, 1,086,869 folders, 1,165.5 GB |
| `D:\` | WizTree 4.35 MFT | 13.21 s (12.09–13.30 s) | — | 3,252 MB | 7,716,236 files, 1,086,874 folders, 1,187.8 GB |
| `C:\` (930 GB NTFS, 5.25M nodes) | Bloodroot 0.11.1 MFT | 14.22 s (13.49–14.90 s) | 13.14 s | **469 MB** | 4,500,228 files, 751,218 folders, 804.3 GB |
| `C:\` | WizTree 4.35 MFT | **11.96 s** (10.41–12.37 s) | — | 2,168 MB | 4,612,787 files, 762,521 folders, 854.2 GB |

On `D:\` Bloodroot finished about 1.38x faster while using one quarter of WizTree's peak memory; on `C:\` WizTree was about 1.19x faster while Bloodroot used about one fifth of the memory. Bloodroot's totals are intentionally different: it counts every unique file's bytes once and emits extra hard-link names as zero-byte nodes, skips NTFS metadata records and orphan/unreachable MFT records, and resolves attribute-list data extents; WizTree reports larger totals from metadata, extra names/hard-link bytes and records outside the reachable directory tree. A raw MFT probe on `C:\` found 6,224 unreachable directories, 7,964 orphan-parent file entries and 4,090 files under unreachable directories; on `D:\` there were none. The live test caught and fixed two real MFT defects before this benchmark: reversed directory/file tree kinds and missing `$ATTRIBUTE_LIST` data sizes (the latter recovered 186.8 GB on `C:\`, including 49.7 GB for `pagefile.sys`).

<details>
<summary>How WizTree gets its speed and remaining headroom for Bloodroot</summary>

WizTree's headline speed comes from reading the NTFS `$MFT` directly instead of calling directory enumeration APIs for every folder. Its 4.34 changelog notes faster MFT scanning and decoding; since 4.20 a folder scan can optionally use MFT as well, but that option is off by default. Bloodroot's Explore MFT reader follows the same raw-MFT principle for whole drives.

Current Bloodroot implementation choices leave measurable headroom (as of 0.15.1):

- **Single-pass spill overhead.** The default path now reads the MFT once and spills packed file entries (48-byte header + UTF-8 name) to an auto-deleted temp file, with the proven two-pass reader as fallback. The spill is uncompressed and peaks at 490.8 MB on `D:\` / 308.2 MB on `C:\`; packing a narrower spill record or batch-grouping files by parent could reduce both its disk footprint and the replay pass.
- **Overlapped I/O and parallel parsing.** Raw MFT reads are sequential 16 MiB windows on one thread. A double-buffered asynchronous read or worker threads parsing independent record batches and merging into one ordered tree writer could overlap the remaining read waits with parsing and the spill writes, at the cost of more memory or more complex ordering.
- **Not a simpler replacement:** `FSCTL_ENUM_USN_DATA` enumerates names with smaller records, but it carries no file sizes. It can help name-only Index search, yet Explore needs the MFT record data for byte-accurate sizes.

</details>

## Dashboard

The **Dashboard** is the landing page for a saved scan and the starting point when no scan exists. Its open sections are read from the current scan without triggering a new one:

- **Current scan** shows the root, file count, total size, scan elapsed/saved state and gives one-click **Explore** and **Rescan**.
- **Findings** shows safe reclaimable space and the number of findings, with a direct link to review them.
- **Collector** shows staged items and the reclaimable estimate once calculated, with a link to review before moving anything.
- **Index** reports whether the Index service is running, how many drives/files are indexed and whether it runs elevated with live USN updates.
- **Largest folders** ranks the top-level folders by size with share bars; click one to open it in Explore.
- **Storage** shows drive usage for the first drives and links to **All disks** for the full list.

Without a saved scan, the Dashboard offers **Open folder…**, **Scan Home Folder** and a **Scan** action on each disk row, while still showing Index status.

## Cleanup workflow

- **Findings.** Detectors cover rebuildable project artifacts such as `node_modules`, Rust `target` trees, web build caches, Flutter outputs, Java/Gradle/Maven outputs, Python virtual environments and caches, CMake build trees, CocoaPods dependencies and Terraform providers. Package caches for Go, Cargo, npm, pnpm, Gradle, Maven, Bun and Dart are included, alongside AI model folders, app caches, Claude Code/Codex histories and unpacked Git objects.
- **Grouped detail.** A grouped finding lists up to five largest locations plus a remainder; each location opens directly in Explore. Collectable rows have an add/remove Collector toggle in both the list and the detail pane. Command-style findings copy a command instead of deleting anything.
- **Collector.** Stage paths from Explore, Findings or by dragging onto Collector. Review the total and per-item sizes, remove individual items, then use **Move to Recycle Bin…**. The confirmation is an in-app dialog, so no PowerShell or message-box process appears. If items share bytes with other files, the estimate says so.
- **Deletion animation.** Moving items to the Recycle Bin plays a purpose-built crimson choreography. A rotating ember vortex with counter-rotating rings, orbiting droplets and a pulsing core sits beside an ink-wave progress ribbon whose glowing wavefront advances with the release count. In the list, each active row is swept by a soft comet of ink and rising sparks, queued rows dim and breathe with slow embers, and released rows settle into a green check. The footer counts released items and the page settles with a clear result notice. Fast moves are paced evenly across the animation, while slow moves can never show more progress than the native Shell worker has actually confirmed.
- **Native moves.** Each path moves through the Windows Shell Recycle Bin directly on the background worker instead of launching one PowerShell process per item. The UI thread stays free to animate and accept input, and findings are pruned incrementally after a move instead of rescanning the whole tree.
- **Progress and closing.** Moving shows the release count and progress ribbon. Closing while a move runs asks whether to keep moving or finish the current item and stop.
- **Recycle Bin verification.** After the native Shell move reports success, every moved path is checked on disk again. Items still present stay visible with an error instead of disappearing silently. Successful moves can be undone in the app's staging history before the Recycle Bin is emptied.
- **Linked worktrees.** Review-only: `.git` pointer worktrees stay out of collection, while rebuildable artifacts inside them such as `node_modules` or Rust `target` can be collected.

[![Collector deletion animation](docs/bloodroot-collector-delete.png)](docs/bloodroot-collector-delete.mp4)

▶ [Watch the Collector deletion animation (MP4, 1240×800, 60 fps, 5.4 s: real-time take + 0.5× replay)](docs/bloodroot-collector-delete.mp4). Recorded with synthetic demo files only.

## Bloodroot Index

The Index is built into the same `bloodroot.exe`. It is an Everything-style instant file search that keeps one index per local drive and updates MFT indexes from the USN journal.

| Area | Details |
| --- | --- |
| **Service** | **Opt-in.** Turn it on once directly in **Index search**, on the **Dashboard**, or in **Settings** (one Windows elevation prompt): this installs and starts the real Windows service `BloodrootIndex` (auto-start, LocalSystem), which runs `index serve --all`. Turning it off stops and removes the Windows service. The Settings card reports install progress and the specific failure reason. The window never starts the service silently. CLI `service start` / `stop` / `status` / `uninstall` remain available. The local pipe is `\.\pipe\BloodrootIndex.v1` (owner-only, remote clients rejected). |
| **Folder indexes** | Non-NTFS volumes and network shares can be added as read-only directory-walk indexes with `bloodroot index folder add PATH` (elevated); the service builds them as walk snapshots and refreshes configured folder snapshots about once a minute. `folder list` and `folder remove PATH` manage the machine-wide list in `%ProgramData%\Bloodroot\index-folders`. |
| **Window** | **Index search** sends debounced queries, shows drive state (MFT + USN or walk snapshot), **Reveal**, **Copy path**, **Save search** and up to six saved-search chips stored in `%LOCALAPPDATA%\Bloodroot\index-filters`. While Index is off or offline the page points to **Settings** instead of starting a background process. |
| **Results** | Up to 2000 hits are shown in a virtualized list, sorted by **Path**, **Name**, **Size** or **Newest**, with **Copy paths** for all visible hits. Up to six excluded folder trees can be added with **Exclude folder…** and removed as chips; matching Index hits are hidden from every search. |
| **Drive modes** | The MFT/USN path needs NTFS and elevation. `index build --walk` works without elevation but produces a manual snapshot that cannot be USN-updated. `build`, `update` and `watch` request UAC when needed; a cancelled prompt or non-NTFS drive falls back clearly. |
| **Multi-drive search** | One `.bri` file per drive in `%LOCALAPPDATA%\Bloodroot\index\<drive>.bri`. Omitting `DRIVE` searches all saved indexes and merges hits; the service searches all loaded drives in memory. |
| **HTTP API** | While the service runs, a read-only loopback JSON API listens on `127.0.0.1:17890` (override with `index serve --http-port N`). See [docs/HTTP_API.md](docs/HTTP_API.md). |
| **Verification** | `index verify C:` compares top-level folder totals with a real directory scan and reports `MISMATCH`/`MISSING` (exit 1). `index info` and `index status` show counts, source, journal tracking and per-drive state. |

### Query language

Implicit AND between terms, `OR` / `|`, parentheses, `-` or `!` negation, quoted values, globs (`*`, `?`), and bounded regex `/pattern/flags`.

| Filter | Example | Meaning |
| --- | --- | --- |
| `name:` `path:` | `name:report` `path:projects` | Match filename or full path |
| `ext:` `type:` `drive:` | `ext:rs` `type:file` `drive:C` | Extension, file/dir type, drive |
| `size:` | `size:>10mb` | `>`, `>=`, `<`, `<=`, `=` with b/kb/mb/gb/tb |
| `modified:` `dm:` | `modified:>=2025-01-01` `dm:>=2025-01-01` | Calendar day, local time |
| `age:` | `age:>30d` | Relative: `s`, `m`, `h`, `d`, `w` |
| `parent:` `infolder:` | `infolder:C:/Users/me` `parent:"C:\\Users\\me"` | Path must equal or be inside this folder |
| `depth:` | `depth:2` | Exact path depth below the drive root |
| `empty:` | `empty:true` | Empty files (and `empty:false` for non-empty files) |
| `startwith:` `sw:` | `startwith:report` | Name starts with the text (also accepts a regex like `/^rep/`) |
| `endwith:` `ew:` | `endwith:.pdf` | Name ends with the text (or regex) |
| `wfn:` `wholefilename:` | `wfn:report.pdf` `wholefilename:report.*` | Whole filename, exact or glob |
| `content:` | `content:todo` or `content:/regex/` | Read-only content search: max 2 MiB per file and 64 MiB per query; skips directories; reports files read |

Index format v3 stores modification dates; v2 files still load with unknown dates and are rewritten on the next build/update. Index entries record names, size, type, parent references and modification time. Hard links are recorded by every non-DOS `$FILE_NAME`: each path is searchable without double-counting bytes.

<details>
<summary>Index safety, bounded parsing and tests</summary>

- **Read-only.** Volumes open with `GENERIC_READ`; nothing is written to the scanned disk. Index files are written atomically.
- **Bounded parsing.** Every NTFS record, attribute, data run and USN entry is length-checked. Malformed data fails the call; the directory lister remains the fallback.
- **Updates and heartbeat.** `update` and the service read the USN journal from the stored position and refresh changed records from the MFT. A stale journal or transient read error triggers an automatic MFT rebuild. The name arena compacts after updates. `watch` repeats on an interval; only access-denied or walk-built indexes stop it.
- **Cycle guard.** Parent references resolve paths with a 256-step cycle guard.
- **Sources and tests.** Index sources live in namespace `bloodroot_index` under `src/index_*.blood` with native helpers in `native/`. The test suite (69 tests) covers synthetic MFT parsing, walk indexing, update merge, name compaction, top-level totals, query language, service JSON, saved-filter parsing, duplicate detection, scanner, snapshots, 3D projection and UI helpers. Added coverage includes MFT drive-root detection, native classifier equivalence with the compressed model and Index exclusion boundary matching.

</details>

## Settings, Index and Explorer integration

Everything on **Settings** (gear icon) is **off by default**, reversible and per-user. Explorer opt-ins write only HKCU and `%LOCALAPPDATA%\Bloodroot`; Bloodroot Index asks once for elevation when you turn it on because its logon task runs with highest privileges.

**Updates.** Bloodroot checks GitHub Releases in the background shortly after launch without blocking the window. When a newer version exists, the top notice says so and **Settings → Install Bloodroot X.Y.Z** downloads the official Setup executable and starts the Windows installer. **Check for updates** in Settings reruns the check manually. The network request only asks the public GitHub release API for the latest tag/assets.

**Folder MFT scan** in Settings opts into MFT scanning for every local NTFS folder; with it off, subfolders use parallel Walk and drive roots still offer UAC for the MFT reader. Elevated CLI `scan PATH --mft` opts in per command, as described under [Explore scans](#explore-scans-mft-and-parallel-walk).

| Setting | What it does | How it is removed |
| --- | --- | --- |
| **Explorer context menu** | Adds **Open in Bloodroot** for folders, drives and folder backgrounds. The command points at the current `bloodroot.exe` with its embedded icon. | Turn off in Settings or uninstall; removes only those exact HKCU keys. |
| **Explorer folder sizes** | Opt-in Windows 11 x64 hook that fills Explorer's native **Size** column for folders. Embeds a hook DLL (built with vendored MinHook, BSD-2-Clause) in `bloodroot.exe`, downloads the matching Microsoft public PDB once per Windows build from `msdl.microsoft.com`, validates the loaded `windows.storage.dll` before detouring, and calculates sizes asynchronously on a bounded low-priority worker. The first enable can take a few seconds while symbols download; later toggles reuse a matching cached hook config and are fast. | Turn off stops the watcher and disables detours; uninstaller also cleans `ExplorerColumn` and cached symbols. |
| **Folder MFT scan** | Opt-in switch for the Explore scan. On: every local NTFS folder scan uses the direct MFT reader (launching the elevated helper with one UAC prompt when the window is not elevated); off: subfolders use the parallel Walk scan. Drive roots always use MFT for the GUI. | Turn off in Settings; read-only scanner, no background process. |
| **Bloodroot Index** | Turns on the built-in background index service: one index per local drive plus optional configured folder indexes, MFT + USN updates for NTFS and periodic walk snapshots for folders/other filesystems. Off means no service, no autostart and no background index. | Turn off in Settings; stops and removes the `BloodrootIndex` Windows service. CLI equivalents: `bloodroot index service install`, `uninstall`, `start` and `stop`. |

<details>
<summary>Explorer folder-size details and limits</summary>

- **No UI-thread walks.** Cache misses return empty immediately and queue the folder. One worker computes recursive logical size with bounded queue, cache and depth, skipping reparse points and network paths, then asks Explorer to refresh the item and folder.
- **Lifecycle.** A hidden `bloodroot.exe explorer-column watch` process registered under `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` injects only into `explorer.exe` and re-injects after Explorer restarts. A per-session mutex keeps one watcher. Turning the switch off removes the Run entry, stops the watcher and disables detours in running Explorer processes; the DLL stays loaded but inert until Explorer restarts. New Explorer processes receive nothing.
- **Network and privacy.** Only symbol address data is downloaded. File names and sizes never leave the machine. Internet access is required on first enable and after Windows updates for the public PDB (about 28 MB, cached in `%LOCALAPPDATA%\Bloodroot\symbols`).
- **Limits.** Windows has no supported global folder-size column API, so this injects a module into `explorer.exe`; some security tools may warn about injected modules. The Size column was verified in Details view; custom sorting modes and other views were not part of the live check. Replacing Explorer's search box is not included and would need a separate Shell namespace/search protocol project.
- **CLI.** `bloodroot explorer-column enable|disable|status|watch|prepare`. Full details: [docs/EXPLORER_FOLDER_SIZE.md](docs/EXPLORER_FOLDER_SIZE.md).

</details>

## Command line

```text
bloodroot                     open the app (Dashboard)
bloodroot PATH                open the app and scan PATH
bloodroot scan PATH [--json | --csv] [--depth N] [--top N] [--mft]
bloodroot findings [PATH] [--json]
bloodroot worktrees [PATH] [--json] [--online]
bloodroot duplicates [PATH] [--min-size N] [--top N] [--json]
bloodroot explorer-column enable|disable|status|watch|prepare
bloodroot index build [DRIVE] [--walk] [--all] [--no-elevate]
bloodroot index search [DRIVE] QUERY [--limit N] [--dirs|--files] [--json] [--service]
bloodroot index update [DRIVE]
bloodroot index watch [DRIVE] [--interval MS]
bloodroot index info [DRIVE]
bloodroot index verify [DRIVE]
bloodroot index serve [--all] [--interval MS]
bloodroot index status
bloodroot index service install|uninstall|start|stop|status
bloodroot index folder add|remove PATH | list
```

```powershell
.\dist\bloodroot.exe scan "$env:USERPROFILE\Downloads" --json
.\dist\bloodroot.exe scan "D:\Games" --mft --json     # elevated console; reads the drive MFT
.\dist\bloodroot.exe scan "$env:USERPROFILE\Downloads" --csv | Set-Content tree.csv
.\dist\bloodroot.exe duplicates "$env:USERPROFILE\Downloads" --min-size 1mb --json
.\dist\bloodroot.exe findings "$env:USERPROFILE\code" --json
.\dist\bloodroot.exe worktrees "$env:USERPROFILE\code" --online --json
.\dist\bloodroot.exe index search "ext:rs size:>1mb" --service --json
```

`scan` reports folder totals from logical file sizes. `--mft` scans an arbitrary folder through the NTFS MFT instead of walking it; it needs an elevated process (a non-elevated console falls back to Walk) and reads the whole drive MFT, so it is aimed at huge folders. `findings` lists known cleanup opportunities and estimates what deleting them would free; `findings` defaults to a 50 MB minimum. `worktrees` reports branch, local state, cached remote state, optional GitHub PR state and a conservative keep/review verdict. `duplicates` groups byte-identical files after size, BLAKE3 fingerprint and full byte comparison (empty files skipped). `scan --csv` exports every folder and file with kind, logical size, descendant file count and modification time (RFC 4180 quoting, full depth by default).

Bloodroot is a GUI-subsystem executable so the window opens without a console. In Windows PowerShell, pipe CLI output when capturing it (`... --json | Set-Content out.json` or `... --json | Out-String`) because PowerShell does not wait for GUI programs when using `>` redirection. `cmd /c` redirection waits as usual.

<details>
<summary>Keyboard shortcuts</summary>

| Shortcut | Action |
| --- | --- |
| Ctrl+1 | Dashboard |
| Ctrl+2 | Orbit layout |
| Ctrl+3 | Outline layout |
| Ctrl+Alt+1 | Sunburst projection |
| Ctrl+Alt+2 | Blocks 3D projection |
| Ctrl+Alt+3 | Treemap projection |
| Ctrl+Shift+F | Index search workspace |
| Ctrl+F or / | Search this scan |
| Ctrl+O | Open folder |
| Ctrl+R | Rescan current folder |
| Ctrl+Shift+D | All disks |
| Ctrl+Shift+S | Toggle sidebar |
| Ctrl+[ / Ctrl+] | Back / Forward |
| Ctrl+I or Space | Show item details |
| Ctrl+Up | Enclosing folder |
| Up / Down | Move selection |
| Left / Right | Collapse / expand folder |
| Home / End | First / last item |
| Enter | Open selected folder or file details |
| Esc / Backspace | Close panel or go up |
| Ctrl+Z | Undo Collector staging change |

</details>

## Build and development

Requirements: Windows 10/11 x64, [Blood 0.0.25](https://github.com/anomalyco/blood), LLVM/Clang 16+ (regular LLVM tools, not MinGW-only), Visual Studio 2022 C++ Build Tools with Windows SDK, Python 3 + Pillow for icon/postbuild scripts, and Inno Setup 6 only for the installer.

Open an x64 Native Tools / Developer PowerShell for VS 2022, then:

```powershell
$env:BLOOD_CC = 'C:\Program Files\LLVM\bin\clang.exe'
blood pkg fetch
blood check src
blood lint src
blood test
python scripts/embed-model.py --check
pwsh -NoProfile -File scripts/build-explorer-hook.ps1
blood build bloodroot.main -o dist/bloodroot.exe --release --opt z --lto full
python scripts/postbuild.py dist/bloodroot.exe
.\scripts\build-installer.ps1                 # Inno Setup 6 (ISCC.exe)
.\dist\bloodroot.exe "$env:USERPROFILE"
```

`scripts/build-explorer-hook.ps1` compiles the opt-in hook DLL and vendored MinHook into `dist\BloodrootExplorerHook.dll`. `scripts/postbuild.py` converts the PE to a Windows GUI subsystem (CLI output reattaches to a parent terminal), embeds `packaging/AppIcon.ico` as the executable/window icon, and embeds the hook DLL as an RCDATA resource. `python scripts/postbuild.py --check dist/bloodroot.exe` fails unless the GUI subsystem, icon group and hook payload are all present; `scripts/build-installer.ps1` runs that check before packaging. Run `python scripts/make-icon.py packaging` after icon changes; edit the version in `package.json` and run `node scripts/sync-version.mjs` to update `package.blood`, `src/version.blood` and `src/index_ipc_proto.blood`, and `--check` verifies they agree; `python scripts/embed-model.py` repacks `src/classify_model.blood` into the compressed native weights after retraining (CI runs `--check`). Release builds use `--release --opt z --lto full`; a postbuilt 0.15.1 portable EXE is about 3.0 MB.

<details>
<summary>Icon source, installer and CI</summary>

- **App icon.** `scripts/make-icon.py` draws a crimson blood drop over one connected five-way root system on a deep oxblood rounded tile. The trunk, taproot and primaries share one filled silhouette; the secondaries fork directly off the primaries. It exports `AppIcon.png` and every ICO size from 16 to 256 px. The sidebar brand in `src/view_sidebar.blood` mirrors the mark with vector primitives and a filled root flare.
- **Installer.** Inno Setup 6.7.3 builds `Bloodroot-Setup-<version>.exe`: per-user install under `%LOCALAPPDATA%\Programs\Bloodroot`, optional Start Menu and desktop shortcuts, uninstaller registered in Windows Settings/Apps, optional launch after setup. The uninstaller runs `bloodroot explorer-column disable`, removes the autostart entry if present, and cleans the opt-in's `ExplorerColumn` directory and cached `Windows.Storage.pdb`.
- **Version and release automation.** The current release line is **0.15.1**. Edit `package.json`, run `node scripts/sync-version.mjs`, and `node scripts/sync-version.mjs --check` verifies the version constants agree; that check is part of the release build. Merging a version bump to `main` runs `.github/workflows/release.yml`, which builds the hook DLL, `dist/bloodroot.exe` and the Setup EXE, uploads both raw (unarchived) artifacts, and creates the matching `v<version>` tag and GitHub Release with the raw `bloodroot.exe` and Setup executable attached. Pushing a matching `v<version>` tag runs the same checks; a tag that does not match `package.blood` fails the build. CodeQL analysis and Dependabot updates run alongside CI.

</details>

## Limits and safety

### Windows details and current limits

- **Logical and allocated sizes.** Sizes are logical file sizes, not NTFS cluster allocation or deduplicated clone accounting. The optional **Allocated** Outline column shows a cluster-rounded allocation estimate (hard links once); it is not NTFS compression, sparse or clone aware. Deletion estimates are approximate. Hard-linked files share one copy of their bytes and are counted once by file id.
- **Saved scans.** A finished scan is written to a compact disk-backed snapshot at `%LOCALAPPDATA%\Bloodroot\last-scan.bin` and memory-mapped on reopen. Older v1/v2 snapshots convert once on load. Moves to the Recycle Bin use private copy-on-write mappings and never rewrite the saved snapshot.
- **Renderer memory.** Bloodroot defaults to the WARP CPU rasterizer to keep memory low: about 30 MB active private working set for an empty window. Clean file-backed snapshot pages are returned to Windows standby cache after findings, restore and CLI folder counting, so a full scan settles at roughly 40–49 MB active working set in the GUI while the helper peaks at 103–160 MB depending on the drive. `BLOODROOT_USE_GPU=1` (or `BLOOD_UI_FORCE_WARP=0`) selects hardware D3D12: animations move off the CPU but about 75–80 MB of GPU driver state stays alive.
- **MFT spill.** The single-read MFT scanner keeps compact file entries in an auto-deleted temp file next to the snapshot's own temp files (490.8 MB peak measured on an 8.7M-node `D:\`, 308.2 MB on a 5.2M-node `C:\`). It needs that free temp space only during a scan and disappears when the scan finishes or the helper exits; if it cannot be created, written or replayed, the two-pass MFT reader takes over.
- **No console windows.** Bloodroot is a GUI-subsystem executable and runs its helpers hidden: the PowerShell-backed folder picker and Recycle Bin actions, Index task setup (`schtasks`) and Index maintenance children never open a visible console or PowerShell window.
- **Background file-watch events** do not rewrite the live tree on Windows. Use **Rescan** or restart to pick up external changes.
- **Index limits.** The MFT/USN path needs NTFS and elevation. Starting `serve` by hand unelevated skips pending drives until Rebuild unless `--all` was passed. Non-NTFS volumes and network folder roots configured with `index folder add` are directory-walk snapshots refreshed periodically, not USN-live indexes; configuring them needs elevation because the list lives under `%ProgramData%`.
- **Explore scan limits.** The GUI requests UAC for local NTFS drive roots and, when **Folder MFT scan** is enabled, for local NTFS subfolders too. Arbitrary-folder MFT scans still read the whole drive MFT once, so tiny folders are faster with Walk. CI covers the synthetic MFT parser and scan harness plus the Walk path; live elevated MFT runs on `C:\` and `D:\` were measured manually and are documented above. Sizes are logical file sizes and hard links count once.
- **Not merged or not included.** Leech's animated layered path cutaway and age/category range filter are not merged; Blocks 3D is Bloodroot's own overview. Replacing Explorer's search box is not included. macOS packaging, APFS tests and AppKit code are not part of this repository.
- **Restored scans and dates.** Files and folders carry last-write time from the same directory listing; Outline and details show `Modified …`, and older saved scans without timestamps show "not recorded" until rescanned.

### Safety

- **Nothing is deleted automatically.** Findings are heuristics based on paths and manifests; check every path before moving it. Manage-in-app and command-only findings are never offered for the Recycle Bin.
- **Collector is explicit.** Staged items are only removed after you confirm the Recycle Bin move; each moved path is verified on disk afterwards.
- **Read-only worktree review.** Linked worktrees are review-only. Bloodroot does not run `git worktree remove`, fetch, push or execute repository hooks during review; local Git checks disable hooks, fsmonitor and optional locks, ignore user/system config, and read attributes from the empty tree. `--online` sends only the repository slug and commit hash to GitHub through an authenticated `gh`; the default is offline.
- **Scan and export commands are read-only.** `scan`, `scan --csv`, `duplicates`, `findings`, `worktrees` and Index commands write nothing to the scanned disk or source files.
- **Explorer opt-ins are per-user and reversible.** Folder sizes inject a validated, asynchronous module only into `explorer.exe` on Windows 11 x64; it downloads only Microsoft public symbols and never uploads file names or sizes. Some security products may flag injected modules; leave the hook off if that is not acceptable.

## Credits and license

Bloodroot is MIT licensed. Copyright notices of both upstream projects are preserved in [LICENSE](LICENSE).

- **Petal** by Henry Dennis — https://github.com/henrydennis/petal
- **Leech** by Cyril Tovena — https://github.com/cyriltovena/leech
- **MinHook** by Tsuda Kageyu and contributors — BSD-2-Clause, vendored under `native/explorer_hook/minhook/`

Upstream provenance and the feature transfer map are in [docs/UPSTREAM.md](docs/UPSTREAM.md).
