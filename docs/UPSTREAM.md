# Upstream provenance

Bloodroot is a combined project built from two MIT-licensed Blood applications.
Both upstream copyright notices are kept in the root LICENSE file.

## Petal — foundation

- Repository: https://github.com/henrydennis/petal
- Author: Henry Dennis
- Base version: 0.7.0
- Base commit: 128c4cb317525ba689d3272bafe36d0164d01177

Petal supplies the application structure and visual language: Orbit/Split/Outline,
sunburst/icicle/treemap projections, Collector and cleanup workflow, findings
model, path classifier, CLI JSON conventions and the Blood UI architecture.

For this Windows-first release, the macOS-specific Petal modules (AppKit/Objective-C
menus, Darwin/APFS scanning, snapshot and administrator helper code, macOS
packaging and tests) were moved unchanged into `legacy/macos/`. That directory is
reference material and is not compiled by the root package. The Windows scanner
in `src/win_scan.blood` and platform services in `src/platform.blood` replace the
Darwin-backed layer.

## Leech — transferred capabilities

- Repository: https://github.com/cyriltovena/leech
- Author: Cyril Tovena
- Source commit: bfd18b09766746889d333d6d04b1212d562eecb1

Transferred or adapted in Bloodroot 0.1.0:

- Project build-cache classification for web, Flutter, Java, Python, CMake,
  CocoaPods and Terraform folders, plus additional package-cache locations.
- Read-only Git worktree review rules (local status, lock/in-progress markers,
  upstream/ahead checks, optional GitHub branch and PR verification).
- Linked-worktree marker recognition and conservative keep/review verdicts.
- Git commands keep Leech's safeguards: no optional locks, no lazy fetches,
  no fsmonitor, no hooks, bounded command timeouts and literal GitHub slug
  validation.

Not transferred in this initial slice:

- Leech's animated 3D layered liquid path cutaway.
- Leech's age and category range-filter sidebar and matches-only result list.
- Leech's per-worktree review card in the desktop UI; the review engine is
  available through `bloodroot worktrees` and its summary appears in Findings.

## Asset and benchmark note

The app icon is a Bloodroot-specific crimson sunburst. `docs/bloodroot-windows.png`
is a Windows capture of the current port. The other screenshots/video under
`docs/` are retained from Petal for provenance. `docs/PERFORMANCE.md` records
historical Petal scanner benchmarks and does not measure Bloodroot 0.1.0.