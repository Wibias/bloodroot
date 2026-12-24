# Changelog

## 0.2.0 - 2026-12-24

### Added

- Automatic build and release workflow. Every pull request and push builds
  `bloodroot.exe` as the `bloodroot-windows-x64` artifact; when the version in
  `package.blood` changes on `main`, the workflow creates the matching
  `v<version>` tag and a GitHub Release with the executable attached.
- Advanced CodeQL analysis for Python and JavaScript/TypeScript and Dependabot
  updates for pinned GitHub Actions.

### Changed

- Replaced the manual `Build Windows exe` workflow with the automatic build
  and release workflow.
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
