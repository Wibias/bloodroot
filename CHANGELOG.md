# Changelog

## 0.1.0 - 2026-12-24

Initial public Bloodroot release, built from Petal 0.7.0 and Leech.

### Added

- Leech-derived project build-cache detectors: web build caches, Flutter
  outputs, Java/Gradle/Maven build folders, Python virtual environments and
  caches, CMake build trees, CocoaPods dependencies and Terraform providers.
- Go build and module caches, Maven repository, Bun package cache and Dart
  pub cache cleanup findings.
- Read-only linked Git worktree review with local Git state, cached remote
  state, optional GitHub PR lookup via `gh`, human summaries and JSON output.
- `bloodroot worktrees [PATH] [--json] [--online]` CLI command.
- Coupled worktree findings in the Findings workspace: Bloodroot shows the
  total size and copies per-repository `git worktree list` commands without
  offering removal.
- Pure-VM tests for project classification, marker retention, GitHub origin
  validation, PR parsing, linked-gitdir parsing and CLI argument handling.

### Changed

- Rebranded the Petal 0.7.0 codebase as Bloodroot throughout the package,
  binary, app bundle, scripts, environment variables, UI and documentation.
- Raised the pinned Blood toolchain from 0.0.19 to 0.0.21 and refreshed the
  package lock.
- Preserved Petal and Leech MIT copyright notices in LICENSE and documented
  provenance in docs/UPSTREAM.md.
- Hardened `.git` marker reads: bounded size, regular-file check and
  `O_NOFOLLOW` open instead of following a symlink.

### Not yet merged

- Leech's animated 3D layered file-path cutaway.
- Leech's age/category range-filter panel and matching list.