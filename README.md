# Bloodroot

**See where every byte takes root.**

Bloodroot is a native Windows disk-space explorer written in [Blood](https://github.com/anomalyco/blood). It combines the live proportional map and cleanup workflow of [Petal](https://github.com/henrydennis/petal) with project-focused cleanup findings and read-only Git worktree review from [Leech](https://github.com/cyriltovena/leech). Current release line: **0.9.0**.

![Bloodroot Orbit view with the refreshed drop-and-roots icon](docs/bloodroot-windows.png)

Bloodroot reads file metadata while scanning. Nothing is deleted automatically. Select what you want, review the estimate, and use the Recycle Bin confirmation.

## UI overview

- **Sidebar.** The refreshed crimson blood-drop-and-roots mark and wordmark sit above the workspace navigation: **Explore**, **Findings**, **Collector**, and **Index search**. Below them are **All disks**, **Home**, recent locations and folders, and **Open folder…**. A volume meter with free-space readout sits at the bottom.
- **Top bar.** Back and forward history, breadcrumbs, **Scan details**, **Rescan** (Ctrl+R), **Search this scan** (Ctrl+F), **Settings** (gear), and the dark/light theme switch. While a scan runs in the background, a live **Scanning NN%** button returns to the progress view.
- **Orbit layout.** The map sits beside the expandable folder tree and selection bar. The heading offers only **Orbit** and **Outline**. Chart projections are **Sunburst**, **Blocks 3D**, and **Treemap**. **Color by** switches between folder hierarchy, file kind, and cleanup-safety labels. The center hub reports the current folder or selected item size, and legend/tooltips name slices.
- **Outline layout.** A dense table with Name, Share and Size, plus a **Modified** column when the window has room. Sorting, row expansion, drag-to-Collector, and the inspector preview stay available without rendering the full map.
- **Findings.** Cleanup suggestions split into **All**, **Safe**, and **Review** filters. Grouped findings list up to five largest locations plus a remainder, each location opens directly, and every collectable row has an add/remove Collector toggle. Command-style findings copy their command instead of deleting.
- **Collector.** Staged paths, reclaimable-space estimate, per-item removal, and **Move to Recycle Bin…** with confirmation. During a move, a progress meter shows the current item and count. Closing while a move is active asks whether to keep moving or finish the current item and stop. Successful moves can be undone in the app's staging history before the Recycle Bin is emptied.
- **Index search.** The integrated workspace for the built-in Bloodroot Index. It shows service state (running/offline, elevated or walk snapshots), per-drive index state, live query results with Reveal and Copy actions, **Save search**, and a row of saved-search chips. Up to six queries are stored per user in `%LOCALAPPDATA%\Bloodroot\index-filters`.
- **Settings.** The gear opens two opt-ins: **Explorer context menu** adds per-user **Open in Bloodroot** entries for folders, drives and folder backgrounds. **Explorer folder sizes** enables the native Explorer Size column for folders through a per-user hook, with a live status line and a clear on/off switch.
- **Restore and first paint.** The window is shown before a saved scan is loaded. A responsive **Restoring your last scan** page appears while the snapshot and findings load on a background task. A fresh window appeared in about **125 ms** on the test machine.

### Map projections

**Sunburst** uses tightly bounded filled wedges instead of wide arc strokes. This keeps the WARP renderer from shading whole-ring bounding boxes and drops idle interaction CPU close to zero.

![Orbit with the unified Sunburst and folder tree](docs/bloodroot-windows.png)

**Blocks 3D** replaces the old Icicle rows with extruded blocks sized by folder share. Top, front and side faces are shaded separately, labels scale with the block, and hit testing covers the top and extruded faces.

![Blocks 3D projection](docs/bloodroot-blocks3d.png)

**Hierarchical Treemap** nests folder tiles inside their parent's colour. Parent folders reserve a header for names and sizes, small folders remain visible among larger files, and only the tiny file tail is folded into an aggregated remainder block. Folder share and file sizes are shown inline.

![Hierarchical Treemap projection](docs/bloodroot-treemap.png)

### Settings opt-ins

![Bloodroot Settings](docs/bloodroot-settings.png)

Both switches are off by default and write only per-user state. See [Explorer integration](#explorer-integration) for the folder-size hook details.

## What works on Windows

- **Native Windows interface.** Built with Blood's `ui` package (DirectComposition/D3D12), with Orbit and Outline layouts, Sunburst/Blocks 3D/Treemap projections, sidebar navigation, scan search, Findings, Collector, Index search, Settings and scan details.
- **Lightweight renderer.** Bloodroot defaults to `ui`'s WARP CPU rasterizer to keep memory low and avoid large D3D12 driver allocations (about 30 MB active private working set for an empty window on the development machine). Set `BLOODROOT_USE_GPU=1` (or `BLOOD_UI_FORCE_WARP=0`) for hardware D3D12: rendering moves off the CPU during animations but keeps roughly 75–80 MB of GPU driver state alive. The restored 8.6M-node C: snapshot uses about 42 MB active private working set with the default WARP path.
- **Blood visual language and refreshed identity.** Near-black dark surfaces, crimson accents, Cascadia Mono/Consolas typography, red ink markers and a warm paper light theme. The new app icon is a crimson blood drop feeding a connected five-way root system on a deep oxblood tile. The same mark is embedded in the executable, shown in the title bar/taskbar, and drawn in the sidebar. `python scripts/make-icon.py packaging` reproduces `AppIcon.png` and `AppIcon.ico`.
- **Live recursive scan.** Open a folder from the command line, choose **Open folder…**, or start from your home folder. The map fills in as the worker scans. Hard-linked files share one copy of their bytes and are counted once by file id. The same bulk listing speeds up cleanup estimates.
- **Background scanning.** Switching to Index search, Home, All disks or another location keeps the running scan alive. A requested location is queued until the current scan finishes, and the top bar shows a live **Scanning NN%** shortcut back to the progress view. Only **Cancel** stops a scan. Closing cancels the scan, background estimates and pending index reads immediately.
- **Modification dates.** Files and folders carry their last-write time from the same directory listing. The Outline shows a **Modified** column when the table is wide enough, and inspector/Item details panels show `Modified …`. Older saved scans without timestamps show "not recorded" until the next manual scan.
- **Saved scans and responsive restore.** A finished scan is streamed into a compact disk-backed snapshot at `%LOCALAPPDATA%\Bloodroot\last-scan.bin` and memory-mapped on reopen. The snapshot and findings load on a background task behind the restore page. A fresh disk walk starts only on **Scan**, **Rescan**, **Open folder**, or a `PATH` argument. Older v1/v2 saved scans are converted once on load. Edits such as moving collected items to the Recycle Bin use private copy-on-write mappings and never rewrite the saved scan.
- **Cleanup findings.** Leech-derived detectors find rebuildable project artifacts: `node_modules`, Rust `target` trees, web build caches, Flutter outputs, Java/Gradle/Maven outputs, Python virtual environments and caches, CMake build trees, CocoaPods dependencies and Terraform providers. Package-cache detectors cover Go, Cargo, npm, pnpm, Gradle, Maven, Bun and Dart, alongside AI model folders, app caches, Claude Code/Codex histories and unpacked Git objects.
- **Collector and Recycle Bin.** Stage paths, review the estimate, then move them to the Windows Recycle Bin after confirmation. Restoring a mistaken item remains a Windows Recycle Bin operation. Linked worktree folders and their `.git` pointer stay review-only, while rebuildable artifacts inside a worktree such as `node_modules` or a Rust `target` folder can be collected.
- **Recycle Bin post-move verification.** Every moved path is re-checked on disk after the shell helper reports success. Items still present stay in the tree, Findings and Collector with an error instead of disappearing silently.
- **Read-only Git worktree review.** Inspect linked worktrees without fetching, pushing or deleting. Local Git checks disable hooks, fsmonitor and optional locks, ignore user/system Git config, and read attributes from the empty tree so repository `.gitattributes` filters cannot run. `--online` optionally asks GitHub for branch and PR state through an authenticated `gh`.
- **CSV export and duplicate finder.** `bloodroot scan PATH --csv [--depth N]` writes every folder and file with kind, logical size, descendant file count and modification time (RFC 4180 quoting, full depth by default). `bloodroot duplicates [PATH] [--min-size N] [--top N] [--json]` groups byte-identical files after size, BLAKE3 fingerprint and full byte comparison, reporting reclaimable bytes per group. Empty files are skipped.
- **Saved Index searches.** The Index workspace has **Save search** and bookmark chips for up to six per-user queries. Click a chip to apply it or its `×` to remove it.
- **Bloodroot Index.** Built into the same `bloodroot.exe`: index CLI, background service, Query language and the **Index search** workspace. It keeps one index per local drive, memory-maps saved `.bri` indexes on demand, and updates MFT indexes from the USN journal. See [Bloodroot Index](#bloodroot-index-built-into-bloodrootexe).
- **Explorer integration.** Optional per-user context menu and optional per-user folder-size column hook. See [Explorer integration](#explorer-integration).
- **Local CLI and JSON.** `scan`, `findings`, `worktrees`, `duplicates` and `index search` work without opening a window. JSON documents use `schema_version: 1` and `bloodroot_version`.

## Requirements

- Windows 10 or 11, x86-64
- [Blood 0.0.23](https://github.com/anomalyco/blood)
- LLVM/Clang 16 or newer, with the regular LLVM `clang.exe`, `clang-cl.exe` and `lld-link` (not a MinGW-only Clang)
- Visual Studio 2022 C++ Build Tools and the Windows SDK
- Python 3 with Pillow for `scripts/make-icon.py` and `scripts/postbuild.py`
- Inno Setup 6 only when building the installer

The optional **Explorer folder sizes** hook targets **Windows 11 x64** and uses internal `windows.storage.dll` symbols resolved from Microsoft public symbols. It is not offered on Windows 10.

## Install

Download `Bloodroot-Setup-<version>.exe` from the GitHub Releases page and run it. The installer is built with Inno Setup 6.7.3, installs per user under `%LOCALAPPDATA%\Programs\Bloodroot`, adds Start Menu shortcuts (optional desktop shortcut), registers an uninstaller in Windows Settings/Apps, and can launch Bloodroot when finished. Both the app and index service live in the single `bloodroot.exe`, which is also attached to the release directly for portable use.

The uninstaller runs `bloodroot explorer-column disable` first, removes the per-user autostart entry if present, and cleans the opt-in's `ExplorerColumn` directory and cached `Windows.Storage.pdb`. Uninstalling never touches your files.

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

`scripts/build-explorer-hook.ps1` compiles the opt-in hook DLL and vendored MinHook (BSD-2-Clause) into `dist\BloodrootExplorerHook.dll`. `scripts/postbuild.py` finishes the linked executable: it marks the PE as a Windows GUI program (no console window on launch, CLI output reattaches to a parent terminal), embeds `packaging/AppIcon.ico` as the executable/window icon, and embeds `dist\BloodrootExplorerHook.dll` as the RCDATA resource used by the opt-in. Run `python scripts/make-icon.py packaging` after changing the icon artwork. The source icon is drawn programmatically from a blood drop and one connected root silhouette.

If Visual Studio is not already initialized in your shell, call its `VsDevCmd.bat -arch=x64` before running Blood. The CI workflow shows the complete environment setup.

GitHub Actions builds and publishes the single executable plus installer. The **Build and release** workflow verifies and installs Inno Setup 6.7.3, builds the hook DLL, `dist/bloodroot.exe` and `dist/Bloodroot-Setup-<version>.exe`, uploads both as unarchived artifacts (`bloodroot-windows-x64`, `bloodroot-setup-windows-x64`), and, when the version in `package.blood` changes on `main`, creates the matching `v<version>` tag and GitHub Release with the raw `bloodroot.exe` and Setup executable attached. CodeQL analysis and Dependabot updates run alongside it.

## Command line

```text
bloodroot                     open the app
bloodroot PATH                open the app and scan PATH
bloodroot scan PATH [--json | --csv] [--depth N] [--top N]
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
```

Examples:

```powershell
.\dist\bloodroot.exe scan "$env:USERPROFILE\Downloads" --json
.\dist\bloodroot.exe scan "$env:USERPROFILE\Downloads" --csv | Set-Content tree.csv
.\dist\bloodroot.exe duplicates "$env:USERPROFILE\Downloads" --min-size 1mb --json
.\dist\bloodroot.exe findings "$env:USERPROFILE\code" --json
.\dist\bloodroot.exe worktrees "$env:USERPROFILE\code" --online --json
.\dist\bloodroot.exe index search "ext:rs size:>1mb" --service --json
.\dist\bloodroot.exe explorer-column enable
```

`scan` reports folder totals using logical file sizes on Windows. `findings` lists known cleanup opportunities and estimates what deleting the paths would free. `worktrees` reports each linked worktree's branch, local state, cached remote state, optional GitHub PR state and a conservative keep/review verdict. `duplicates` finds exact duplicate files. `scan --csv` exports the scanned tree for spreadsheets.

Bloodroot is a GUI-subsystem executable so the window opens without a console. In Windows PowerShell, pipe CLI output when capturing it (`... --json | Set-Content out.json` or `... --json | Out-String`) because PowerShell does not wait for GUI programs when using `>` redirection. `cmd /c` redirection waits as usual.

## Bloodroot Index (built into bloodroot.exe)

`bloodroot.exe index` is the built-in index CLI, background service and window search backend. It gives Bloodroot Everything-style instant file search without walking every folder. The legacy top-level spellings (`bloodroot build`, `bloodroot search`, `bloodroot serve`, ...) keep working. `bloodroot index ...` is the documented form.

```powershell
# one-time autostart setup (UAC prompt; runs elevated at logon)
.\dist\bloodroot.exe index service install
# or run the service by hand (UAC prompt for MFT; walk fallback if cancelled)
.\dist\bloodroot.exe index serve --all
# build one drive explicitly (read-only MFT, fastest)
.\dist\bloodroot.exe index build C:
# without elevation: snapshot from the directory lister (slower)
.\dist\bloodroot.exe index build C: --walk
.\dist\bloodroot.exe index search "ext:rs size:>1mb" --service
.\dist\bloodroot.exe index search "modified:>=2025-01-01" --service
.\dist\bloodroot.exe index search "age:>30d" --service
.\dist\bloodroot.exe index update C:
.\dist\bloodroot.exe index watch C: --interval 2000
.\dist\bloodroot.exe index info
.\dist\bloodroot.exe index verify C:
.\dist\bloodroot.exe index status
```

### Does it work, and how?

- **Background service and autostart.** `serve` keeps one index per local fixed/removable drive and answers queries over `\\.\pipe\BloodrootIndex.v1` with an owner-only security descriptor and `PIPE_REJECT_REMOTE_CLIENTS`. `service install` registers the per-user `BloodrootIndex` logon task with highest privileges and starts it. `service uninstall` removes it. `service start|stop|status` manage or inspect it. Without the task, the Bloodroot window starts the service once on demand and reuses it for every search.
- **Window integration.** **Index search** in the sidebar (Ctrl+Shift+F) sends debounced queries to the service and shows hits with Reveal in Explorer and Copy path. The strip under the field shows drive state (MFT + USN or walk snapshot, indexing, updating, pending), and **Rebuild index** asks the service to rebuild every drive.
- **Saved searches.** **Save search** stores the current query as a chip (up to six per user, newest first). Click a chip to apply it and run the search again, or click `×` to remove it. The list lives in `%LOCALAPPDATA%\Bloodroot\index-filters`.
- **Multi-drive search.** One saved `.bri` per drive. `search QUERY` without a drive loads all saved indexes, merges and sorts hits, and includes the drive. `search C: QUERY` stays single-drive. The service searches all loaded drives in memory.
- **Query language.** Implicit AND between terms, `OR` / `|`, parentheses, `-` or `!` negation, quoted values, globs (`*`, `?`), and bounded regex `/pattern/flags`. Fields: `name:`, `path:`, `ext:`, `type:file|dir`, `drive:C`, `size:>10mb` (`> >= < <= =`, b/kb/mb/gb/tb), `modified:2025-01-01` / `modified:>=2025-01-01` / `modified:<2025-01-01` (calendar days, local time), `age:>30d` (`s`/`m`/`h`/`d`/`w`, relative to now), and `content:term` or `content:/regex/`. Content search reads at most 2 MiB per file and 64 MiB per query, skips directories for positive content terms, and reports how many files it read. Regex patterns are limited to 256 bytes and 100,000 matching steps.
- **Dates in the index.** MFT and directory-walk entries carry the file modification time. Index format v3 adds the timestamp. Existing v2 files still load with unknown dates and are rewritten as v3 on the next build/update. `modified:` and `age:` filters use that recorded time.
- **Fast metadata path.** Plain ASCII name/extension/type/drive/size queries over the memory-mapped service evaluate directly against mmap bytes without allocating a string for every indexed entry. Non-ASCII, path, content, glob and regex queries keep the general path.
- **Does it work?** Yes. `--walk` needs no special rights and works on any drive. The MFT/USN path needs NTFS and elevation. `build`, `update` and `watch` request UAC when needed. Cancelling the prompt or choosing a non-NTFS drive falls back to a walk snapshot for `build` and gives a clear hint for `update`/`watch`. An installed logon task starts `serve` elevated without a per-logon prompt.
- **MFT versus walk.** An MFT-built index records the USN journal position and updates incrementally every interval. A walk index is a snapshot: it answers search/status/verify but cannot be USN-updated. Rebuild it with **Rebuild index** in the window, `build C: --walk`/`build --all`, or restart `serve` with an explicit drive/`--all`.
- **How do I check it?** `verify C:` compares top-level folder totals with a real directory scan and reports `MISMATCH`/`MISSING` (exit code 1). `info` shows counts, source, journal tracking and stored path. `status` shows the running service, elevation and per-drive state.

All index sources live in the main project (namespace `bloodroot_index` under `src/index_*.blood`), with native helpers in `native/` compiled into `bloodroot.exe`. `bloodroot.exe index serve` re-launches the same executable hidden and unelevated when the window starts it.

- **Read-only by construction.** The volume is opened with `GENERIC_READ` only. Nothing is written to the scanned disk. The index lives in `%LOCALAPPDATA%\Bloodroot\index\<drive>.bri` and is written atomically.
- **Bounded parsing.** Every NTFS record, attribute, data run and USN entry is length-checked before it is read. Malformed data fails the call and the directory lister remains the fallback.
- **Updates and heartbeat.** `update` and the service read the USN journal from the stored position and refresh changed records from the MFT. A stale journal or transient read error triggers an automatic MFT rebuild instead of stopping. The name arena is compacted after updates. `watch` repeats that on an interval. Only access-denied or walk-built indexes stop it.
- **Hard links are recorded by name.** Every non-DOS `$FILE_NAME` of a record is indexed. The primary name counts its bytes once, extra names stay searchable with the real size, and any hard-link path finds the file without double-counting space.
- **Index layout.** Entries are sorted by MFT record number, names live in a UTF-8 arena, and path resolution follows parent references with a 256-step cycle guard. A walk-built index reports its source as "directory walk (fallback)" and cannot be USN-updated.
- **Tests.** 63 tests cover the MFT parser on synthetic records, walk indexing, update merge, name compaction, top-level totals, the full query language including `modified:`/`age:`, service JSON handling, saved-filter parsing, duplicate detection and the app's scanner, bulk listing, snapshots, 3D projection and UI helpers. `docs/EXPLORER_FOLDER_SIZE.md` covers the opt-in hook. Run everything with `blood test`.

## Explorer integration

Both integrations are off by default and configured from **Settings** (the gear icon). They write only HKCU keys and files under `%LOCALAPPDATA%\Bloodroot`. No administrator rights, HKLM writes or system-file changes are involved.

- **Explorer context menu.** Adds or removes per-user **Open in Bloodroot** entries under `HKCU\Software\Classes\Directory\shell\Bloodroot`, `Drive\shell\Bloodroot` and `Directory\Background\shell\Bloodroot`. The command points at the current `bloodroot.exe` with its embedded icon. Turning it off removes only those exact keys.
- **Explorer folder sizes (opt-in hook).** Shows recursive folder sizes in Explorer's native **Size** column in Details view.
  - A hook DLL is compiled from `native/explorer_hook/hook_dll.cpp` plus vendored MinHook (BSD-2-Clause) and embedded in `bloodroot.exe`. On opt-in it is extracted to `%LOCALAPPDATA%\Bloodroot\ExplorerColumn\BloodrootExplorerHook.dll`.
  - Bloodroot reads the CodeView identity from `System32\windows.storage.dll` and downloads the matching Microsoft public PDB once per Windows build from `msdl.microsoft.com` into `%LOCALAPPDATA%\Bloodroot\symbols`. It resolves the five internal functions into `hook-config.bin`. Only symbol address data leaves the network. File names and sizes never do.
  - The hook validates the loaded `windows.storage.dll` timestamp and image size against the config before installing any detour. If a Windows update changes the module, it refuses to hook until symbols are re-prepared and folder Size cells stay empty.
  - A hidden `bloodroot.exe explorer-column watch` process registered in `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` injects the DLL only into `explorer.exe` and re-injects after Explorer restarts. A per-session mutex keeps one watcher. The DLL's control thread disables all detours when the watcher exits.
  - Folder calculation is asynchronous. A cache miss returns empty immediately and enqueues the folder. One low-priority worker computes recursive logical size with a bounded queue, cache and directory depth, skips reparse points and network paths, and asks Explorer to refresh the item and folder. Explorer's UI thread never waits for a recursive walk.
  - Turning the switch off removes the HKCU Run entry, stops the watcher and disables the detours in running Explorer processes. The DLL stays loaded but inert in existing Explorer processes until Explorer restarts, and new Explorer processes receive nothing. Press F5 if a displayed cell has not refreshed yet. The uninstaller calls the same disable path.
  - CLI equivalents: `bloodroot explorer-column enable|disable|status|watch|prepare`. Full details: [docs/EXPLORER_FOLDER_SIZE.md](docs/EXPLORER_FOLDER_SIZE.md).

### Explorer folder-size limitations

- Opt-in is **Windows 11 x64 only** and relies on internal `windows.storage.dll` functions resolved from Microsoft public symbols for the installed build. Major Windows updates can invalidate the symbol/config pair until it is re-prepared.
- Internet access is required on first enable and after Windows updates to fetch the public PDB (about 28 MB). The cache lives under `%LOCALAPPDATA%\Bloodroot\symbols`.
- Because Windows has no supported global folder-size column API, this injects a module into `explorer.exe`. Some security tools may warn about injected modules.
- The Size column display was verified in Details view. Custom cross-type sorting options and other view modes were not part of the live check.
- **Replacing Explorer's search box is not included.** That requires a separate Shell namespace/search protocol project. Use Bloodroot Index search inside the app.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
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

## Windows details and current limits

- Windows sizes are **logical file sizes**, not NTFS cluster allocation or deduplicated clone accounting. Deletion estimates count files under selected paths and are approximate.
- The Bloodroot Index MFT/USN path needs NTFS and elevation. Non-NTFS volumes or unelevated runs use `--walk` snapshots. The installed logon task runs elevated. Starting `serve` by hand unelevated skips pending drives until Rebuild unless `--all` was passed explicitly. Index entries carry names, size, type, parent references and modification time.
- The index service memory-maps saved indexes on demand and stays light even for multi-million-entry drives. The interactive scan tree is also memory-mapped from its compact v3 snapshot: only the visible frame and pending findings/surveys are cached, mutations are private copy-on-write, and closing or cancelling never waits for estimates or saves to finish. On NTFS, hard-link deduplication uses a sparse page bitset. Other filesystems use an exact hash fallback.
- The default WARP renderer keeps the empty window near 30 MB active private working set and ~42 MB with the full 8.6M-node C: snapshot. Hardware D3D12 is available through `BLOODROOT_USE_GPU=1` when lower animation CPU use matters more than memory.
- Background file-watch events do not rewrite the live tree on Windows. Use **Rescan** or restart to pick up external changes.
- Administrator helper, Full Disk Access prompts and APFS snapshot controls are macOS-only features and are disabled in the Windows build.
- The Leech animated layered path cutaway and its age/category range filter panel are not merged yet. Bloodroot has its own extruded Blocks 3D overview.
- The macOS app packaging, APFS tests and AppKit code are not part of this repository. Upstream Petal and Leech remain linked below and in [docs/UPSTREAM.md](docs/UPSTREAM.md).

## Safety

- Cleanup suggestions are heuristics based on paths and manifests. Check every path before moving it.
- **Manage in app** and command-only findings are never offered for the Recycle Bin.
- Linked worktrees are review-only. Bloodroot does not run `git worktree remove`, fetch, push or execute repository hooks during review.
- `--online` sends only the repository slug and commit hash to GitHub through `gh`. The default is offline.
- `duplicates` and `scan --csv` only read files and write to stdout. Duplicate groups require matching size, fingerprint and full byte comparison.
- Explorer context-menu changes and the folder-size hook are per-user, opt-in and reversible from Settings. The folder-size hook downloads only Microsoft public symbols; it never uploads file names or sizes.
- The folder-size hook is an in-process Explorer modification. It validates the Windows module before hooking and disables its detours when turned off or when its watcher exits. Some security products may flag injected modules; leave it off if that is not acceptable.

## Development

```powershell
blood check src
blood lint src
blood test
pwsh -NoProfile -File scripts/build-explorer-hook.ps1
blood build bloodroot.main -o dist/bloodroot.exe
python scripts/postbuild.py dist/bloodroot.exe
```

Useful regeneration commands:

```powershell
python scripts/make-icon.py packaging       # AppIcon.png + AppIcon.ico (Pillow)
node scripts/sync-version.mjs               # sync package.blood/version/service constants
.\scripts\build-installer.ps1               # Inno Setup 6
```

The app icon source lives in `scripts/make-icon.py`. It draws a crimson blood drop over one connected five-way root system on a deep oxblood rounded tile, then exports every ICO size from 16 to 256 pixels. The trunk, taproot and primaries share one filled silhouette, and the secondaries fork directly off the primaries. The sidebar brand in `src/view_sidebar.blood` mirrors that mark with vector primitives and a filled root flare.

Upstream provenance and the feature transfer map are in [docs/UPSTREAM.md](docs/UPSTREAM.md).

## Credits and license

Bloodroot is MIT licensed. It is built on:

- **Petal** by Henry Dennis — https://github.com/henrydennis/petal
- **Leech** by Cyril Tovena — https://github.com/cyriltovena/leech
- **MinHook** by Tsuda Kageyu and contributors — BSD-2-Clause, vendored under `native/explorer_hook/minhook/` for the opt-in Explorer hook.

Both upstream Bloodroot projects are MIT licensed and their copyright notices are preserved in [LICENSE](LICENSE).

