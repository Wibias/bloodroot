# Changelog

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
- Pure-VM tests for Windows paths, project classification, GitHub origin
  validation, PR parsing, linked-gitdir parsing and CLI argument handling.
- Bloodroot-specific crimson sunburst app icon and a Windows screenshot.

### Changed

- Root package now targets Windows x64 with Blood 0.0.21; macOS/Petal sources,
  packaging scripts and tests are preserved under `legacy/macos/`.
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