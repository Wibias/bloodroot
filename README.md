# Bloodroot

**See where every byte takes root.**

Bloodroot is a native macOS disk-space explorer built with [Blood](https://github.com/anomalyco/blood) and Metal. It combines the exact APFS-aware map and cleanup workflow of [Petal](https://github.com/henrydennis/petal) with project-focused cleanup findings and read-only Git worktree review from [Leech](https://github.com/cyriltovena/leech).

Bloodroot only reads metadata during normal scanning. It never deletes automatically: select what you want, review the paths and estimate, then confirm moving items to the Trash.

## What it does

- **Live exact map.** Orbit, Split and Outline layouts, with sunburst, icicle and treemap projections that appear while the scan runs.
- **Accurate macOS accounting.** Allocated sizes match Finder's on-disk numbers. Hard links count once, APFS clones are understood for deletion estimates, and snapshots, purgeable space and protected-folder reads are shown in Scan details.
- **Cleanup with reasons.** Findings are labelled **Safe to delete**, **Review first** or **Manage in app**, with commands copied for tools that own their cleanup (Homebrew, Docker, pnpm, `git gc` and others).
- **Project build-cache detection.** Leech-derived rules find rebuildable artifacts inside normal project folders, including web build caches, Flutter builds, Java/Gradle/Maven outputs, Python virtual environments and caches, CMake build trees, CocoaPods dependencies and Terraform providers. Go, Maven, Bun and Dart package caches are covered too.
- **Linked Git worktree review.** Inspect linked worktrees without fetching, pushing or deleting anything. Local Git checks run with hooks, fsmonitor and optional locks disabled. `--online` optionally asks GitHub for branch and pull-request state through an authenticated `gh`.
- **Collector and Undo.** Stage files and folders, compare reclaimed space and confirm the Trash move. `⌘Z` restores a recent Collector change before anything is deleted.
- **Local CLI and JSON.** `scan`, `findings` and `worktrees` work without opening a window.

## Requirements

- Apple silicon Mac (arm64)
- macOS 15 or later
- Xcode Command Line Tools 16.3 or later
- Blood 0.0.21, matching `toolchain` in `package.blood`

## Build and run

```bash
git clone https://github.com/Wibias/bloodroot.git
cd bloodroot
blood pkg fetch
blood check src tools
blood lint src tools
blood test --release
blood run --release bloodroot.main -- "$HOME"
```

App-bundle and DMG builds are produced by:

```bash
scripts/bundle.sh
scripts/bundle.sh --dmg
scripts/verify-dmg.sh dist/Bloodroot.dmg
```

For a signed and notarized build:

```bash
BLOODROOT_SIGN_ID="Developer ID Application: Your Name (TEAMID)" \
BLOODROOT_NOTARY_PROFILE=bloodroot-notary \
scripts/bundle.sh --dmg
```

Save the notary profile once with `xcrun notarytool store-credentials bloodroot-notary`.

## Command line

```text
bloodroot                     open the app
bloodroot PATH                open the app and scan PATH
bloodroot scan PATH [--json] [--depth N] [--top N]
bloodroot findings [PATH] [--json]
bloodroot worktrees [PATH] [--json] [--online]
```

Examples:

```bash
bloodroot scan ~/Library --json --depth 3 --top 10
bloodroot findings ~/code --json
bloodroot worktrees ~/code
bloodroot worktrees ~/code --online --json
```

`scan` reports allocated folder sizes. `findings` lists known cleanup opportunities and, for collectable entries, what deleting the paths would actually free. `worktrees` reports each linked worktree's branch, local state, cached remote state, optional GitHub PR state and a conservative keep/review verdict.

JSON documents use `schema_version: 1` and `bloodroot_version`. The `worktrees` action is `worktree_list`; its commands only list worktrees and its `frees_bytes` is always null.

## Safety

- Cleanup suggestions are heuristics based on paths and manifests. Check every path before moving it.
- **Manage in app** and command-only findings are never offered for the Trash.
- Linked worktrees are review-only. Bloodroot does not run `git worktree remove`, fetch, push, or run repository hooks during review.
- `--online` sends only the repository slug and commit hash to GitHub through `gh`; the default remains completely offline.
- Full Disk Access is optional. Protected-folder reading runs through a separate helper and never makes the whole app run as root.

## Differences from the upstream projects

Bloodroot starts from Petal 0.7.0 and adds Leech-derived project detectors and worktree review. The current map and Collector remain Petal's architecture.

Not yet merged from Leech:

- the animated 3D layered file-path cutaway
- the age/category range-filter panel and matching list

These are tracked as follow-up work rather than silently claimed as complete. See [docs/UPSTREAM.md](docs/UPSTREAM.md) for provenance and the transfer map.

## Development

```bash
blood check src tools
blood lint src tools
blood test --release
blood run --release bloodroot.trainer.main -- eval
blood run --release bloodroot.apfs_check.main
```

The APFS integration check creates and mounts a temporary disk image and needs macOS. The path-classifier trainer is documented in [tools/path-classifier/README.md](tools/path-classifier/README.md).

## Download

[Download Bloodroot 0.1.0 (DMG)](https://github.com/Wibias/bloodroot/releases/latest/download/Bloodroot-0.1.0.dmg) once a release artifact is published.

## Credits and license

Bloodroot is MIT licensed. It is built on:

- **Petal** by Henry Dennis — https://github.com/henrydennis/petal
- **Leech** by Cyril Tovena — https://github.com/cyriltovena/leech

Both upstream projects are MIT licensed; their copyright notices are preserved in [LICENSE](LICENSE).
