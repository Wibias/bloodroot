# Upstream provenance

Bloodroot is a combined project built from two MIT-licensed Blood applications.
Both upstream copyright notices are kept in the root LICENSE file.

## Petal — foundation

- Repository: https://github.com/henrydennis/petal
- Author: Henry Dennis
- Base version: 0.7.0
- Base commit: 128c4cb317525ba689d3272bafe36d0164d01177

Petal supplies the main application architecture: the Blood + Metal desktop
UI, live and incremental scanning, APFS allocation and clone accounting, exact
deletion estimates, snapshots and purgeable space, the Orbit/Split/Outline
layouts, sunburst/icicle/treemap projections, search, Collector, Trash safety,
administrator helper, path classifier, CLI and JSON schema.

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

## Performance notes

`docs/PERFORMANCE.md` is retained from Petal and records historical Petal scanner benchmarks, not Bloodroot 0.1.0 measurements.

## Asset note

The app icon has been redrawn as a crimson Bloodroot sunburst. The existing
screenshots/video under `docs/` are retained from the Petal base for provenance
and reference; replace them after a macOS capture pass so the public
presentation matches the Bloodroot name.
