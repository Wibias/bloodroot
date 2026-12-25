# Bloodroot

**See where every byte takes root.**

Bloodroot is a native Windows disk-space explorer written in [Blood](https://github.com/anomalyco/blood). It combines the live proportional map and cleanup workflow of [Petal](https://github.com/henrydennis/petal) with project-focused cleanup findings and read-only Git worktree review from [Leech](https://github.com/cyriltovena/leech).

![Bloodroot running on Windows](docs/bloodroot-windows.png)

Bloodroot reads file metadata while scanning. Nothing is deleted automatically: select what you want, review the estimate, and use the Recycle Bin confirmation.

## Simple overview

**NATIVE NO-BLOAT UI. Small. Only needed when someone asks for it.**

Bloodroot answers one question: where did the space go, and what is safe to clear? It is a single native Windows executable written in Blood, with no web view, bundled runtime or telemetry. For a quick text overview, skip the window:

```powershell
.\dist\bloodroot.exe scan "$env:USERPROFILE\Downloads"
```

That prints the folder total and its largest items, largest first. Open the native window by running `bloodroot PATH` or choosing a folder in the app; add `--json` to `scan`, `findings` or `worktrees` for scripts.

## What works on Windows

- **Native Windows interface.** Built with Blood's `ui` package (DirectComposition/D3D12), with Orbit, Split and Outline layouts, sunburst/icicle/treemap projections, sidebar navigation, search and scan details.
- **Blood visual language.** A near-black dark theme with crimson accents and monospace typography is the default; a warm paper light theme stays one click away in the toolbar. Surfaces, tinted badges, underline tabs and red ink markers follow Blood's site and `ui.kit` design language.
- **Live recursive scan.** Open a folder from the command line, choose **Open folder…**, or start from your home folder. The map fills in as the worker scans. Hard-linked files share one copy of their bytes and are counted once by file id. The same listing speeds up cleanup estimates.
- **Modification dates.** Files and folders carry their last-write time from the same directory listing. The Outline shows a `Modified` column when the table is wide enough, and the inspector and Item details panel show `Modified …` for the selected item. Older saved scans without timestamps show "not recorded" until the next manual scan.
- **Saved scans.** A finished scan is saved to `%LOCALAPPDATA%\Bloodroot\last-scan.bin` and restored when the app reopens, so launching Bloodroot shows the last result immediately. A fresh walk of the disk only starts when you ask for one: **Scan**, **Rescan** (Ctrl+R), **Open folder** or a `PATH` argument on the command line.
- **Orbit breakdown.** The Orbit view pairs the sunburst with a right-hand breakdown column that names every slice of the current folder with its colour, size and share. Branches rotate through a 12-ink palette and each child derives its ink from its parent and sibling slot, so large folders such as `Users` break into distinct hues instead of one flat colour; the Outline rows and inspector preview use the same inks.
- **Blood identity.** Dark near-black surfaces, crimson accents, Cascadia Mono/Consolas typography, a crimson sunburst wordmark in the sidebar, and an embedded app icon that appears in the title bar, taskbar and File Explorer. The executable is a GUI-subsystem program, so starting it opens no extra console window.
- **Cleanup findings.** Leech-derived project detectors find rebuildable artifacts inside normal project folders: `node_modules`, Rust `target` trees, web build caches, Flutter builds, Java/Gradle/Maven outputs, Python virtual environments and caches, CMake build trees, CocoaPods dependencies and Terraform providers. Package caches include Go, Cargo, npm, pnpm, Gradle, Maven, Bun and Dart, alongside AI model folders, app caches, Claude Code/Codex histories and unpacked Git objects.
- **Collector and Recycle Bin.** Stage paths in the Collector and move the selection to the Windows Recycle Bin after confirmation. Restoring a mistaken item stays a Windows Recycle Bin operation. Linked worktree folders and their `.git` pointer stay review-only, while rebuildable artifacts inside a worktree (such as `node_modules` or a Rust `target` folder) can be collected like any other finding.
- **Read-only Git worktree review.** Inspect linked worktrees without fetching, pushing or deleting anything. Local Git checks run with hooks, fsmonitor and optional locks disabled, ignore user and system Git config, and read attributes from the empty tree so a repository's `.gitattributes` filters cannot run. Run Git checks only on repositories you trust. `--online` optionally asks GitHub for branch and pull-request state through an authenticated `gh`.
- **Local CLI and JSON.** `scan`, `findings`, `worktrees` and `search` work without opening a window.
- **Bloodroot Index (optional extension).** A separate console app, `bloodroot-index.exe`, builds a read-only NTFS index straight from the Master File Table and keeps it fresh from the USN journal, so whole-drive name search is instant. `bloodroot-index build C:` needs an elevated prompt and never writes to the volume; `--walk` builds the same index through the directory lister without elevation. `search`, `update`, `watch`, `info` and `verify` work on the saved index. The extension is its own Blood project in `extensions/index` (own `package.blood`, `src/`, `native/` and tests, depending only on std), so the repository is a small monorepo of two separate projects. The MFT parser is bounds-checked and any failure falls back to the normal scanner.

## Requirements

- Windows 10 or 11, x86-64
- Blood 0.0.22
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
blood build bloodroot.main -o dist/bloodroot.exe
python scripts/postbuild.py dist/bloodroot.exe
Push-Location extensions/index
blood test
blood build bloodroot_index.main -o ..\..\dist\bloodroot-index.exe
Pop-Location
.\dist\bloodroot.exe "$env:USERPROFILE"
```

`scripts/postbuild.py` finishes the linked executable: it marks the PE as a Windows GUI program (no console window on launch, CLI output reattaches to a parent terminal) and embeds `packaging/AppIcon.ico` as the executable and window icon. Run `python scripts/make-icon.py packaging` after changing the icon artwork; it writes both `AppIcon.png` and the multi-size `AppIcon.ico`.

If Visual Studio is not already initialized in your shell, call its `VsDevCmd.bat -arch=x64` before running Blood. The CI workflow shows the complete environment setup.

GitHub Actions builds and publishes the executable: the **Build and release** workflow runs on pull requests and pushes, uploads the raw, unzipped `dist/bloodroot.exe` (`bloodroot-windows-x64`) and `dist/bloodroot-index.exe` (`bloodroot-index-windows-x64`) artifacts, and, when the version in `package.blood` changes on `main`, creates the matching `v<version>` tag and a GitHub Release with both executables attached directly for download (no ZIP archive). CodeQL analysis and Dependabot version updates run alongside it.

## Command line

```text
bloodroot                     open the app
bloodroot PATH                open the app and scan PATH
bloodroot scan PATH [--json] [--depth N] [--top N]
bloodroot findings [PATH] [--json]
bloodroot worktrees [PATH] [--json] [--online]
```

Examples:

```powershell
.\dist\bloodroot.exe scan "$env:USERPROFILE\Downloads" --json
.\dist\bloodroot.exe findings "$env:USERPROFILE\code" --json
.\dist\bloodroot.exe worktrees "$env:USERPROFILE\code" --online --json
```

`scan` reports folder totals using logical file sizes on Windows. `findings` lists known cleanup opportunities and estimates what deleting the paths would free. `worktrees` reports each linked worktree's branch, local state, cached remote state, optional GitHub PR state and a conservative keep/review verdict.

Bloodroot is a GUI-subsystem executable so the window opens without a console. In Windows PowerShell, pipe CLI output when capturing it (`... --json | Set-Content out.json` or `... --json | Out-String`), because PowerShell does not wait for GUI programs when using `>` redirection; `cmd /c` redirection waits as usual.

JSON documents use `schema_version: 1` and `bloodroot_version`. The `worktrees` action is `worktree_list`; its commands only list worktrees and its `frees_bytes` is always null.

## Bloodroot Index extension

`bloodroot-index.exe` is an optional console extension that gives Bloodroot Everything-style instant file search without walking every folder:

```powershell
# elevated terminal: read-only MFT build (fastest)
.\dist\bloodroot-index.exe build C:
# without elevation: same index from the directory lister (slower)
.\dist\bloodroot-index.exe build C: --walk
.\dist\bloodroot-index.exe search C: report --limit 20
.\dist\bloodroot-index.exe update C:
.\dist\bloodroot-index.exe watch C: --interval 2000
.\dist\bloodroot-index.exe info C:
.\dist\bloodroot-index.exe verify C:
```

### Does it work, and how?

- **Is it part of the app?** It is a separate console executable shipped in the same GitHub release. The Bloodroot window opens, scans, saves scans and cleans up without it; it never starts the indexer for you. The GUI's search does not read the `.bri` index yet, so index search is currently a command-line feature of `bloodroot-index.exe` (or `--json` for scripts).
- **Does it work?** Yes. `build C: --walk` needs no special rights and works on any drive; it is covered by the extension tests together with the MFT parser, search, update merge and `verify`. The faster MFT path (`build C:` without `--walk`) and USN updates (`update`, `watch`) need an NTFS volume and an elevated terminal. Without elevation, or on a non-NTFS volume, they stop with a clear message instead of guessing.
- **What is the difference?** An MFT-built index can be kept fresh from the USN journal, so `update` and `watch` only process changes since the stored USN. A `--walk` index is a read-only snapshot built through the normal directory lister; it answers `search`/`info`/`verify`, but cannot be USN-updated and must be rebuilt with `--walk` to refresh it.
- **How do I check it?** Run `bloodroot-index.exe verify C:`: it compares the index totals of every top-level folder with a real directory scan and prints `MISMATCH` or `MISSING` (exit code 1) when something differs. `info C:` shows file/folder counts, source (MFT or directory walk), whether the USN journal is tracked, and the stored path and USN position.
- **Where are the details?** [extensions/index/README.md](extensions/index/README.md) lists the source files, storage format, commands and safety checks.

The extension lives in its own project folder, `extensions/index`, with its own `package.blood`, `src/`, `native/` and tests; run `blood check`, `blood lint`, `blood test` and `blood build bloodroot_index.main` from that folder. It depends only on std and can be built, tested and released on its own.

- **Read-only by construction.** The volume is opened with `GENERIC_READ` only; nothing is written to the disk. The index lives in `%LOCALAPPDATA%\Bloodroot\index\<drive>.bri` and is written atomically.
- **Bounded parsing.** Every NTFS record, attribute, data run and USN entry is length-checked before it is read; malformed data fails the call and the directory lister remains the fallback. The MFT/USN path requires NTFS and an elevated terminal; without elevation `build` explains the requirement and `--walk` builds the same index from directories.
- **Updates and heartbeat.** `update` reads the USN journal from the stored USN and refreshes changed records from the MFT; a stale journal or a transient read error triggers an automatic MFT rebuild instead of stopping, and the name arena is compacted after updates. `watch` repeats that on an interval; only access-denied or walk-built indexes stop it.
- **Hard links are recorded by name.** Every non-DOS `$FILE_NAME` of a record is indexed: the primary name counts its bytes once (files, folders, bytes stats) and extra names stay searchable link entries carrying the real size, so any hard-link path finds the file without double-counting space.
- **Verification.** `bloodroot-index verify C:` compares the index totals of every top-level folder with a real directory scan and reports any file-count or byte mismatch or missing path.
- **Index layout.** Entries are sorted by MFT record number, names live in a UTF-8 arena, and path resolution follows parent references with a 256-step cycle guard. A walk-built index reports its source as "directory walk (fallback)" and cannot be USN-updated.
- **Tests.** `extensions/index/src/tests.blood` covers the MFT record parser on synthetic records (name, parent, size, kind, hard-link names, garbage), directory-walk indexing, search filters, the update merge (rename, delete, hard links), name compaction and top-level totals. The app keeps its own scanner and bulk-listing tests in `src/windows_tests.blood`.

## Windows details and current limits

- Windows sizes are **logical file sizes**, not NTFS cluster allocation or deduplicated clone accounting. Deletion estimates count the files under the selected paths and are approximate.
- The Bloodroot Index MFT/USN path needs NTFS and an elevated terminal; non-NTFS volumes or unelevated runs use `--walk` (directory lister). The index is a search aid: file sizes come from the MFT `$DATA` attribute (or the `$FILE_NAME` size when an attribute list holds the data), matching logical file sizes.
- Background file-watch events do not currently rewrite the live tree on Windows; use **Rescan** or restart to pick up external changes.
- Administrator helper, Full Disk Access prompts and APFS snapshot controls are macOS-only features and are disabled in the Windows build.
- The Leech animated 3D layered path cutaway and its age/category range filter panel are not merged yet.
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
blood build bloodroot.main -o dist/bloodroot.exe
python scripts/postbuild.py dist/bloodroot.exe
```

Upstream provenance and the feature transfer map are in [docs/UPSTREAM.md](docs/UPSTREAM.md).

## Credits and license

Bloodroot is MIT licensed. It is built on:

- **Petal** by Henry Dennis — https://github.com/henrydennis/petal
- **Leech** by Cyril Tovena — https://github.com/cyriltovena/leech

Both upstream projects are MIT licensed; their copyright notices are preserved in [LICENSE](LICENSE).

