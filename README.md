# Bloodroot

**See where every byte takes root.**

Bloodroot is a native Windows disk-space explorer written in [Blood](https://github.com/anomalyco/blood). It combines the live proportional map and cleanup workflow of [Petal](https://github.com/henrydennis/petal) with project-focused cleanup findings and read-only Git worktree review from [Leech](https://github.com/cyriltovena/leech).

![Bloodroot running on Windows](docs/bloodroot-windows.png)

Bloodroot reads file metadata while scanning. Nothing is deleted automatically: select what you want, review the estimate, and use the Recycle Bin confirmation.

## Install

Download `Bloodroot-Setup-<version>.exe` from the GitHub Releases page and run it. The installer is built with Inno Setup 6.7.3, installs per user under `%LOCALAPPDATA%\Programs\Bloodroot`, adds Start Menu shortcuts (optional desktop shortcut), registers an uninstaller in Windows Settings/Apps, and can launch Bloodroot when finished. The raw `bloodroot.exe` stays attached to the release for portable use; both contain the app and the index service in one file.

## Simple overview

**NATIVE NO-BLOAT UI. Small. Only needed when someone asks for it.**

Bloodroot answers one question: where did the space go, and what is safe to clear? It is a single native Windows executable written in Blood, with no web view, bundled runtime or telemetry. For a quick text overview, skip the window:

```powershell
.\dist\bloodroot.exe scan "$env:USERPROFILE\Downloads"
```

That prints the folder total and its largest items, largest first. Open the native window by running `bloodroot PATH` or choosing a folder in the app; add `--json` to `scan`, `findings` or `worktrees` for scripts.

## What works on Windows

- **Native Windows interface.** Built with Blood's `ui` package (DirectComposition/D3D12), with Orbit and Outline layouts, sunburst/Blocks 3D/treemap projections, sidebar navigation, search and scan details. Orbit pairs the map with an expandable folder tree; Outline shows the table with an inspector preview.
- **Lightweight renderer.** Bloodroot defaults to `ui`'s WARP CPU rasterizer to keep memory low and avoid large D3D12 driver allocations (about 30 MB active private working set for an empty window on the development machine). Set `BLOODROOT_USE_GPU=1` (or `BLOOD_UI_FORCE_WARP=0`) to opt into hardware D3D12: that moves rendering work off the CPU during animations but keeps roughly 75–80 MB of GPU driver state alive. The WARP path is slower during continuous hover/animation on very large windows.
- **Blood visual language.** A near-black dark theme with crimson accents and monospace typography is the default; a warm paper light theme stays one click away in the toolbar. Surfaces, tinted badges, underline tabs and red ink markers follow Blood's site and `ui.kit` design language.
- **Live recursive scan.** Open a folder from the command line, choose **Open folder…**, or start from your home folder. The map fills in as the worker scans. Hard-linked files share one copy of their bytes and are counted once by file id. The same listing speeds up cleanup estimates.
- **Background scanning.** Switching to Index search, Home, All disks or another location keeps the running scan alive; a requested location is queued until the current scan finishes, and the top bar shows a live `Scanning NN%` shortcut back to the progress view. Only **Cancel** stops a scan. Closing the window cancels the scan, background estimates and pending index reads immediately.
- **Modification dates.** Files and folders carry their last-write time from the same directory listing. The Outline shows a `Modified` column when the table is wide enough, and the inspector and Item details panel show `Modified …` for the selected item. Older saved scans without timestamps show "not recorded" until the next manual scan.
- **Saved scans.** A finished scan is streamed into a compact disk-backed snapshot at `%LOCALAPPDATA%\Bloodroot\last-scan.bin` and memory-mapped when the app reopens, so launching Bloodroot shows the last result immediately without keeping a multi-million-node tree in the heap. The snapshot and findings load on a background task while the window shows a responsive restore page. A fresh walk of the disk only starts when you ask for one: **Scan**, **Rescan** (Ctrl+R), **Open folder** or a `PATH` argument on the command line. Older v1/v2 saved scans are converted once on load; edits such as moving collected items to the Recycle Bin use a private copy-on-write mapping and never rewrite the saved scan.
- **Blood map projections.** Sunburst draws tight filled wedges so the WARP renderer never rasterises whole-ring bounding boxes. Blocks 3D replaces Icicle with extruded folder blocks sized by share, and the hierarchical Treemap nests subfolders inside their parent colour with readable headers, inline sizes and a tiny-file remainder block.
- **CSV export and duplicate finder.** `bloodroot scan PATH --csv [--depth N]` exports every folder and file with kind, logical size, descendant file count and modification time (RFC 4180 quoting). `bloodroot duplicates [PATH] [--min-size 1mb] [--top N] [--json]` groups byte-identical files after size, BLAKE3 fingerprint and full byte comparison.
- **Saved Index searches.** The Index search workspace has **Save search** and bookmark chips for up to six per-user queries (`%LOCALAPPDATA%\Bloodroot\index-filters`), alongside `modified:` and `age:` filters backed by recorded modification times.
- **Explorer opt-in.** The gear in the top bar opens Settings. There, **Explorer context menu** adds or removes per-user **Open in Bloodroot** entries for folders, drives and folder backgrounds. **Explorer folder sizes** is an off-by-default opt-in that shows recursive folder sizes in Explorer's native **Size** column. It uses a per-user hook DLL embedded in `bloodroot.exe` and injected only into `explorer.exe`, plus a hidden `explorer-column watch` process registered in HKCU Run. On first enable and after Windows updates it downloads Microsoft public symbols (~28 MB) for `windows.storage.dll`, validates the loaded module identity, and keeps folder calculation off Explorer's UI thread with a bounded low-priority worker and cache. Turning it off removes the Run entry and disables the detours in running Explorer processes; the uninstaller does the same. No admin rights, HKLM writes or system-file changes are involved. Some security tools may flag injected modules, and replacing Explorer's search box is still not supported (that is a separate Shell namespace/search protocol project). Details: [docs/EXPLORER_FOLDER_SIZE.md](docs/EXPLORER_FOLDER_SIZE.md).
- **Blood identity.** Dark near-black surfaces, crimson accents, Cascadia Mono/Consolas typography, a crimson sunburst wordmark in the sidebar, and an embedded app icon that appears in the title bar, taskbar and File Explorer. The executable is a GUI-subsystem program, so starting it opens no extra console window.
- **Cleanup findings.** Leech-derived project detectors find rebuildable artifacts inside normal project folders: `node_modules`, Rust `target` trees, web build caches, Flutter builds, Java/Gradle/Maven outputs, Python virtual environments and caches, CMake build trees, CocoaPods dependencies and Terraform providers. Package caches include Go, Cargo, npm, pnpm, Gradle, Maven, Bun and Dart, alongside AI model folders, app caches, Claude Code/Codex histories and unpacked Git objects.
- **Collector and Recycle Bin.** Stage paths in the Collector and move the selection to the Windows Recycle Bin after confirmation. Restoring a mistaken item stays a Windows Recycle Bin operation. Linked worktree folders and their `.git` pointer stay review-only, while rebuildable artifacts inside a worktree (such as `node_modules` or a Rust `target` folder) can be collected like any other finding.
- **Read-only Git worktree review.** Inspect linked worktrees without fetching, pushing or deleting anything. Local Git checks run with hooks, fsmonitor and optional locks disabled, ignore user and system Git config, and read attributes from the empty tree so a repository's `.gitattributes` filters cannot run. Run Git checks only on repositories you trust. `--online` optionally asks GitHub for branch and pull-request state through an authenticated `gh`.
- **Local CLI and JSON.** `scan`, `findings`, `worktrees` and `search` work without opening a window.
- **Bloodroot Index (built into the same executable).** `bloodroot.exe index ...` provides the index CLI, the background service and the Index search workspace, so there is only one executable to download or build. The service keeps an in-memory index per local drive over an owner-only local pipe and refreshes MFT-built indexes from the USN journal. The **Index search** workspace in Bloodroot (sidebar or Ctrl+Shift+F) searches every indexed drive live without spawning a process per query, with drive status, Rebuild, Reveal and Copy actions. The service can be installed as an elevated logon task with `bloodroot index service install`; manual starts auto-elevate for MFT builds or fall back to directory-walk snapshots. Queries support operators, globs, bounded regex, size/path/ext/type/drive filters and bounded content search. The index sources live in `src/index_*.blood` and its native helpers in `native/` next to the app scanner.
- **Lightweight service and clear findings.** The background service memory-maps saved `.bri` files on demand instead of loading parsed indexes into its heap, and runs builds/USN updates as short-lived child processes. Grouped findings in the window show their largest five locations with sizes and the combined remainder, and each location row can be opened directly.

## Requirements

- Windows 10 or 11, x86-64
- Blood 0.0.23
- LLVM/Clang 16 or newer (use the regular LLVM build with `clang.exe` and `lld-link`, not a MinGW-only clang)
- Visual Studio 2022 C++ Build Tools and the Windows SDK

## Build and run

Open an **x64 Native Tools / Developer PowerShell for VS 2022** so the MSVC include and library variables are set, then:

```powershell
$env:BLOOD_CC = 'C:\Program Files\LLVM\bin\clang.exe'
blood pkg fetch
blood check src
blood lint src
blood test
pwsh -NoProfile -File scripts/build-explorer-hook.ps1
blood build bloodroot.main -o dist/bloodroot.exe
python scripts/postbuild.py dist/bloodroot.exe
.\scripts\build-installer.ps1                       # uses Inno Setup 6 (ISCC.exe)
.\dist\bloodroot.exe "$env:USERPROFILE"
```

`scripts/postbuild.py` finishes the linked executable: it marks the PE as a Windows GUI program (no console window on launch, CLI output reattaches to a parent terminal), embeds `packaging/AppIcon.ico` as the executable and window icon, and embeds `dist\BloodrootExplorerHook.dll` for the optional Explorer folder-size integration. Run `python scripts/make-icon.py packaging` after changing the icon artwork; it writes both `AppIcon.png` and the multi-size `AppIcon.ico`. `scripts/build-explorer-hook.ps1` needs Clang and the MSVC C++ Build Tools/Windows SDK (MinHook is vendored under `native/explorer_hook/minhook`, BSD-2-Clause).

If Visual Studio is not already initialized in your shell, call its `VsDevCmd.bat -arch=x64` before running Blood. The CI workflow shows the complete environment setup.

GitHub Actions builds and publishes the single executable plus installer: the **Build and release** workflow verifies and installs Inno Setup 6.7.3, builds `dist/bloodroot.exe` and `dist/Bloodroot-Setup-<version>.exe`, uploads both as unarchived artifacts (`bloodroot-windows-x64`, `bloodroot-setup-windows-x64`), and, when the version in `package.blood` changes on `main`, creates the matching `v<version>` tag and a GitHub Release with the raw `bloodroot.exe` and the Setup executable attached directly for download. CodeQL analysis and Dependabot version updates run alongside it.

## Command line

```text
bloodroot                     open the app
bloodroot PATH                open the app and scan PATH
bloodroot scan PATH [--json | --csv] [--depth N] [--top N]
bloodroot findings [PATH] [--json]
bloodroot worktrees [PATH] [--json] [--online]
bloodroot duplicates [PATH] [--min-size N] [--top N] [--json]
bloodroot explorer-column enable|disable|status|watch
bloodroot index build [DRIVE] [--walk] [--all] [--no-elevate]
bloodroot index search [DRIVE] QUERY [--limit N] [--dirs|--files] [--json] [--service]
bloodroot index serve [--all] [--interval MS]
bloodroot index status
bloodroot index service install|uninstall|start|stop|status
```

Examples:

```powershell
.\dist\bloodroot.exe scan "$env:USERPROFILE\Downloads" --json
.\dist\bloodroot.exe scan "$env:USERPROFILE\Downloads" --csv | Set-Content tree.csv
.\dist\bloodroot.exe duplicates "$env:USERPROFILE\Downloads" --min-size 1mb --json
.\dist\bloodroot.exe findings "$env:USERPROFILE\code" --json
.\dist\bloodroot.exe worktrees "$env:USERPROFILE\code" --online --json
.\dist\bloodroot.exe index search "ext:rs size:>1mb" --service --json
```

`scan` reports folder totals using logical file sizes on Windows. `findings` lists known cleanup opportunities and estimates what deleting the paths would free. `worktrees` reports each linked worktree's branch, local state, cached remote state, optional GitHub PR state and a conservative keep/review verdict.

Bloodroot is a GUI-subsystem executable so the window opens without a console. In Windows PowerShell, pipe CLI output when capturing it (`... --json | Set-Content out.json` or `... --json | Out-String`), because PowerShell does not wait for GUI programs when using `>` redirection; `cmd /c` redirection waits as usual.

JSON documents use `schema_version: 1` and `bloodroot_version`. The `worktrees` action is `worktree_list`; its commands only list worktrees and its `frees_bytes` is always null.

## Bloodroot Index (built into bloodroot.exe)

`bloodroot.exe index` is the built-in index CLI, background service and window search backend that gives Bloodroot Everything-style instant file search without walking every folder. The legacy top-level spellings (`bloodroot build`, `bloodroot search`, `bloodroot serve`, ...) keep working; `bloodroot index ...` is the documented form:

```powershell
# one-time autostart setup (UAC prompt; runs elevated at logon)
.\dist\bloodroot.exe index service install
# or run the service by hand (UAC prompt for MFT; walk fallback if cancelled)
.\dist\bloodroot.exe index serve --all
# build one drive explicitly (read-only MFT, fastest)
.\dist\bloodroot.exe index build C:
# without elevation: snapshot from the directory lister (slower)
.\dist\bloodroot.exe index build C: --walk
.\dist\bloodroot.exe index search report --limit 20
.\dist\bloodroot.exe index search "ext:rs size:>1mb content:todo" --service
.\dist\bloodroot.exe index update C:
.\dist\bloodroot.exe index watch C: --interval 2000
.\dist\bloodroot.exe index info
.\dist\bloodroot.exe index verify C:
.\dist\bloodroot.exe index status
```

### Does it work, and how?

- **Background service and autostart.** `serve` keeps one index per local fixed/removable drive in memory and answers queries over `\\.\pipe\BloodrootIndex.v1` with the owner-only default security descriptor and `PIPE_REJECT_REMOTE_CLIENTS`. `service install` registers `BloodrootIndex` as a per-user logon task with highest privileges and starts it; `service uninstall` removes it; `service start|stop|status` manage/check it. Without the task, the Bloodroot window starts the service once on demand and reuses it for every search.
- **Window integration.** **Index search** in the sidebar (Ctrl+Shift+F) sends debounced queries to the service and shows hits with Reveal in Explorer and Copy path. The strip under the field shows each drive as ready (MFT + USN or walk snapshot), indexing, updating or pending; **Rebuild index** asks the service to rebuild every drive.
- **Multi-drive search.** One saved `.bri` per drive. `search QUERY` without a drive loads all saved indexes, merges and sorts hits, and includes the drive; `search C: QUERY` stays single-drive. The service searches all loaded drives in memory.
- **Query language.** Implicit AND between terms, `OR` / `|`, parentheses, `-` or `!` negation, quoted values, globs (`*`, `?`), and bounded regex `/pattern/flags`. Fields: `name:`, `path:`, `ext:`, `type:file|dir`, `drive:C`, `size:>10mb` (`> >= < <= =`, b/kb/mb/gb/tb), `modified:2025-01-01` / `modified:>=2025-01-01` / `modified:<2025-01-01` (calendar days, local time), `age:>30d` (`s`/`m`/`h`/`d`/`w`, relative to now), and `content:term` or `content:/regex/`. Content search reads at most 2 MiB per file and 64 MiB per query, skips directories for positive content terms, and reports how many files it read. Regex patterns are limited to 256 bytes and 100,000 matching steps.
- **Does it work?** Yes. `--walk` needs no special rights and works on any drive; the MFT/USN path needs NTFS and elevation. `build`, `update` and `watch` request UAC elevation when needed; cancelling the prompt or choosing a non-NTFS drive falls back to a directory-walk snapshot for `build` and reports a clear hint for `update`/`watch`. `serve` uses MFT + USN updates when elevated and walk snapshots otherwise. An installed logon task starts `serve` elevated without a per-logon prompt.
- **MFT vs walk.** An MFT-built index records the USN journal position and is updated incrementally every interval (loaded by `serve` at startup). A walk index is a snapshot: it answers search/status/verify but cannot be USN-updated; rebuild it with **Rebuild index** in the window, `build C: --walk`/`build --all`, or restart `serve` with an explicit drive/`--all`.
- **How do I check it?** `verify C:` compares top-level folder totals with a real directory scan and prints `MISMATCH`/`MISSING` (exit code 1). `info` shows counts, source, journal tracking and stored path; `status` shows the running service, elevation and per-drive state.
- **Where are the details?** The index sources live in `src/index_*.blood` with native helpers in `native/` next to the app scanner.

All index sources live in the main project (namespace `bloodroot_index` under `src/index_*.blood`); the app and the service are compiled into the one `bloodroot.exe` with `blood build bloodroot.main`. The service is re-launched from the same executable with `bloodroot.exe index serve` (hidden and unelevated when the window starts it).

- **Read-only by construction.** The volume is opened with `GENERIC_READ` only; nothing is written to the disk. The index lives in `%LOCALAPPDATA%\Bloodroot\index\<drive>.bri` and is written atomically.
- **Bounded parsing.** Every NTFS record, attribute, data run and USN entry is length-checked before it is read; malformed data fails the call and the directory lister remains the fallback.
- **Updates and heartbeat.** `update` and the service read the USN journal from the stored position and refresh changed records from the MFT; a stale journal or a transient read error triggers an automatic MFT rebuild instead of stopping, and the name arena is compacted after updates. `watch` repeats that on an interval; only access-denied or walk-built indexes stop it.
- **Hard links are recorded by name.** Every non-DOS `$FILE_NAME` of a record is indexed: the primary name counts its bytes once (files, folders, bytes stats) and extra names stay searchable link entries carrying the real size, so any hard-link path finds the file without double-counting space.
- **Verification.** `bloodroot index verify C:` compares the index totals of every top-level folder with a real directory scan and reports any file-count or byte mismatch or missing path.
- **Index layout.** Entries are sorted by MFT record number, names live in a UTF-8 arena, and path resolution follows parent references with a 256-step cycle guard. A walk-built index reports its source as "directory walk (fallback)" and cannot be USN-updated.
- **Tests.** `src/index_tests.blood` covers the MFT record parser on synthetic records (name, parent, size, kind, modification time, hard-link names, garbage), directory-walk indexing, the update merge (rename, delete, hard links), name compaction and top-level totals. `src/index_query_tests.blood` covers the full query language including `modified:`/`age:` and `src/index_service_tests.blood` covers filters, content reading, regex, size/path/type/negation, multi-drive merging and drive detection; the service file also tests JSON request handling. The app keeps its own scanner, bulk-listing, disk-backed snapshot, 3D projection, saved-filter and duplicate-finder tests under `src/`. All 63 tests run with one `blood test`.

## Windows details and current limits

- Windows sizes are **logical file sizes**, not NTFS cluster allocation or deduplicated clone accounting. Deletion estimates count the files under the selected paths and are approximate.
- The Bloodroot Index MFT/USN path needs NTFS and an elevated process; non-NTFS volumes or unelevated runs use `--walk` (directory lister snapshots). The installed logon task runs elevated; starting `serve` by hand unelevated skips pending drives until Rebuild unless `--all` was passed explicitly. Index entries carry names, size, type, parent references and modification time; `modified:` and `age:` filters use that recorded time. Index format v3 adds the timestamp, existing v2 files still load (with unknown dates) and are upgraded on the next build/update. Regex and glob matching fold ASCII case; non-ASCII bytes match literally.
- The index service memory-maps saved indexes on demand and stays light even for multi-million-entry drives. The window's interactive scan tree is also memory-mapped from its compact v3 snapshot: only the visible frame and pending findings/surveys are cached, mutations are private copy-on-write, and closing or cancelling never waits for estimates or saves to finish. On NTFS, hard-link deduplication uses a sparse page bitset; other filesystems use an exact hash fallback. The default WARP renderer keeps the empty window near 30 MB active private working set (~42 MB with the full 8.6M-node C: snapshot); hardware D3D12 is available through `BLOODROOT_USE_GPU=1` when lower animation CPU use matters more than memory.
- Background file-watch events do not currently rewrite the live tree on Windows; use **Rescan** or restart to pick up external changes.
- **Explorer folder sizes** is opt-in, Windows 11 x64 only, and relies on internal `windows.storage.dll` functions resolved from Microsoft public symbols for the installed build. Windows updates can invalidate the symbol/config pair; the hook validates the module and refuses to install rather than patching unknown code. The PDB download needs Internet access on first enable and after updates; files and folder names never leave the machine. Turning the toggle off leaves the DLL loaded but inert in existing Explorer processes until Explorer restarts; new Explorer processes do not receive it once disabled. Explorer's search box is not replaced.
- Administrator helper, Full Disk Access prompts and APFS snapshot controls are macOS-only features and are disabled in the Windows build.
- The Leech animated layered path cutaway and its age/category range filter panel are not merged yet; Bloodroot has its own extruded Blocks 3D overview.
- The macOS app packaging, APFS tests and AppKit code are not part of this repository; the upstream Petal and Leech projects remain linked below and in [docs/UPSTREAM.md](docs/UPSTREAM.md).

## Safety

- Cleanup suggestions are heuristics based on paths and manifests. Check every path before moving it.
- **Manage in app** and command-only findings are never offered for the Recycle Bin.
- Linked worktrees are review-only. Bloodroot does not run `git worktree remove`, fetch, push, or execute repository hooks during review.
- `--online` sends only the repository slug and commit hash to GitHub through `gh`; the default is offline.

## Development

```powershell
blood check src
blood lint src
blood test
pwsh -NoProfile -File scripts/build-explorer-hook.ps1
blood build bloodroot.main -o dist/bloodroot.exe
python scripts/postbuild.py dist/bloodroot.exe
```

Upstream provenance and the feature transfer map are in [docs/UPSTREAM.md](docs/UPSTREAM.md).

## Credits and license

Bloodroot is MIT licensed. It is built on:

- **Petal** by Henry Dennis — https://github.com/henrydennis/petal
- **Leech** by Cyril Tovena — https://github.com/cyriltovena/leech

Both upstream projects are MIT licensed; their copyright notices are preserved in [LICENSE](LICENSE).

