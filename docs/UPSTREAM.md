# Upstream provenance

Bloodroot is a combined project built from two MIT-licensed Blood applications.
Both upstream copyright notices are kept in the root LICENSE file.

## Petal — foundation

- Repository: https://github.com/henrydennis/petal
- Author: Henry Dennis
- Base version: 0.7.0
- Base commit: 128c4cb317525ba689d3272bafe36d0164d01177

Petal supplies the application structure and visual language: originally
Orbit/Split/Outline and sunburst/icicle/treemap projections (Bloodroot now unifies
Orbit around the split map/tree layout and uses Blocks 3D instead of Icicle),
Collector and cleanup workflow, findings
model, path classifier, CLI JSON conventions and the Blood UI architecture.

The macOS-specific Petal modules (AppKit/Objective-C menus, Darwin/APFS scanning,
snapshot and administrator helper code, macOS packaging and tests) are not
included in this repository; Petal remains available at the linked repository
under its MIT license. The Windows scanner in `src/win_scan.blood` and platform
services in `src/platform.blood` replace the Darwin-backed layer.

## Leech — transferred capabilities

- Repository: https://github.com/cyriltovena/leech
- Author: Cyril Tovena
- Source commit: bfd18b09766746889d333d6d04b1212d562eecb1

Transferred or adapted in Bloodroot 0.1.0:

- Project build-cache classification from Leech's `bloat.blood` rules:
  `node_modules` beside `package.json`, Rust `target` trees, web build caches
  (`.next`, `.nuxt`, `.turbo`, `.svelte-kit`, `.parcel-cache`, `.angular`),
  Flutter builds and `.dart_tool`, Java/Gradle/Maven outputs, Python virtual
  environments and caches, CMake build trees, CocoaPods `Pods` beside a
  `Podfile`, and Terraform providers.
- Leech's manifest markers (`.git`, `Cargo.toml`, `package.json`,
  `pyvenv.cfg`, `CACHEDIR.TAG`, `pubspec.yaml`, `build.gradle(.kts)`,
  `pom.xml`, `Podfile`, `CMakeCache.txt`) and its rule that hidden folders,
  `Library` and app bundles are never treated as projects.
- Read-only Git worktree review rules (local status, lock/in-progress markers,
  upstream/ahead checks, optional GitHub branch and PR verification).
- Linked-worktree marker recognition and conservative keep/review verdicts.
- Git commands keep Leech's safeguards: no optional locks, no lazy fetches,
  no fsmonitor, no hooks, bounded command timeouts and literal GitHub slug
  validation.

Leech's remaining `Kind` locations (Xcode DerivedData/archives/simulators,
AI model folders, Go build/module caches, app caches, Trash and unpacked Git
objects) are covered by Bloodroot's Petal-derived location catalog or the
`node_modules`/`Cargo` passes in `src/findings.blood`.

Not transferred in this initial slice:

- Leech's animated 3D layered liquid path cutaway.
- Leech's age and category range-filter sidebar and matches-only result list.
- Leech's per-worktree review card in the desktop UI; the review engine is
  available through `bloodroot worktrees` and its summary appears in Findings.

## Asset and benchmark note

The app icon is a Bloodroot-specific crimson blood drop feeding a connected
five-way root system on a deep oxblood tile (`packaging/AppIcon.png`). The sidebar brand mark
in `src/view_sidebar.blood` draws the same motif with vector primitives.
`docs/bloodroot-dashboard.png`, `docs/bloodroot-windows.png`,
`docs/bloodroot-blocks3d.png`, `docs/bloodroot-treemap.png` and
`docs/bloodroot-settings.png` are Windows captures of the current port using
synthetic demo data. Upstream screenshots, videos and scanner benchmarks remain
available in the linked Petal repository.
