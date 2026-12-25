# Bloodroot Index

Optional extension app for [Bloodroot](../../README.md): an Everything-style,
read-only NTFS index written in Blood. It is its own project inside the
repository (`package.blood`, `src/`, `native/`), depends only on `std`, and
builds as `bloodroot-index.exe`.

## Does it work, and how?

Yes. The extension is both a CLI and a background service (`serve`). The
Bloodroot window starts it once on demand (or at logon via `service install`)
and sends searches over an owner-only local named pipe, so no query runs an
extra process. The **Index search** workspace (sidebar or Ctrl+Shift+F) shows
hits from all indexed drives with Reveal and Copy actions. The app's normal
scan is separate and keeps saving its own tree in `last-scan.bin`.

There are two ways to build the index:

- `build C:` reads the NTFS Master File Table directly. It is the fastest path
  and the only one that records the USN journal position, so `update`, `watch`
  and the service's heartbeat can apply later changes without rebuilding. It
  requires NTFS and elevation; `build`, `update`, `watch` and `serve` prompt
  with UAC when needed. A cancelled prompt or a non-NTFS volume falls back to
  a directory-walk snapshot where applicable. The volume is opened read-only.
- `build C: --walk` builds the same index through the normal directory lister.
  It works without elevation on any drive but is a snapshot: `search`, `info`
  and `verify` work, while USN updates do not. Rebuild with `--walk` to refresh.

`serve [--all] [--interval MS]` keeps one index per local fixed/removable
drive in memory. When elevated it builds missing NTFS drives from the MFT and
updates them from the USN journal (including a full MFT rebuild on a stale
journal); unelevated it loads existing indexes and serves walk snapshots.
`serve DRIVE` or `serve --all` builds missing drives explicitly. `service
install` registers a per-user `BloodrootIndex` logon task with highest
privileges (UAC prompt), `service uninstall` removes it, and `service
start|stop|status` manage and inspect it. `status` prints the running service,
elevation and per-drive state; `search --service` sends a query to it.

`update C:` reads the USN journal from the stored position and refreshes
changed records from the MFT, falling back to a full MFT rebuild when the
journal is stale. `watch C:` repeats that heartbeat on an interval. `verify
C:` compares top-level totals with a real directory scan and exits non-zero on
a mismatch. `info` prints all saved indexes (or one) with counts, source and
USN position.

### Query language

Implicit AND, `OR` / `|`, parentheses, `-` or `!` negation, quoted values,
globs (`*`, `?`), and bounded regex `/pattern/flags` (case-insensitive;
pattern max 256 bytes, 100,000 matching steps). Fields: `name:`, `path:`,
`ext:`, `type:file|dir`, `drive:C`, `size:>10mb` (operators `> >= < <= =`,
suffixes b/kb/mb/gb/tb, decimal 1000), and `content:term` or
`content:/regex/`. Content search reads up to 2 MiB per file and 64 MiB per
query. Search without a drive merges every saved index and sorts by path;
`search C: QUERY` stays single-drive. JSON output includes `drive`.

The index is stored atomically at `%LOCALAPPDATA%\Bloodroot\index\<drive>.bri`
(override the state directory with `BLOODROOT_STATE_DIR`).

## Commands

```powershell
# read-only MFT build (needs an elevated Administrator terminal)
bloodroot-index.exe build C:
# same index through the bulk directory lister, no elevation, slower
bloodroot-index.exe build C: --walk
bloodroot-index.exe build --all
bloodroot-index.exe search report --limit 20
bloodroot-index.exe search C: report --limit 20
bloodroot-index.exe search "ext:rs size:>1mb content:todo" --service
bloodroot-index.exe update C:
bloodroot-index.exe watch C: --interval 2000
bloodroot-index.exe info
bloodroot-index.exe verify C:
bloodroot-index.exe serve --all
bloodroot-index.exe status
bloodroot-index.exe service install
bloodroot-index.exe service uninstall
```

`verify` compares the index totals of every top-level folder with a real
directory walk and reports `MISMATCH` or `MISSING` (exit code 1).

## Layout

- `src/sys.blood` - FFI bindings: `WinListSys` (bulk lister), `NtfsSys`
  (MFT/USN helpers), `WinIpcSys` (local named pipe, hidden spawn, exe path)
  and `WinAdminSys` (elevation, runas, drive type/filesystem/exe path).
- `src/util.blood` - size/count formatting, path joining, millisecond clock.
- `src/model.blood` - `IndexEntry`, `NtfsIndex`, path resolution, top-level
  totals and summary (plus the legacy test helper `legacy_search`).
- `src/query.blood` - query parser, glob/regex engine, three-valued
  evaluation and content-aware matching; `query_tests.blood` covers it.
- `src/index_search.blood` - compiled-query search over one or more indexes,
  path resolution on demand and bounded content reads.
- `src/service.blood` - `serve`, maintenance thread (build/update/heartbeat),
  named-pipe request handling and service state.
- `src/service_commands.blood` - `status`, `service` task management and
  `search --service`.
- `src/ipc_proto.blood` - newline-delimited JSON request/response messages.
- `src/drives.blood` - local fixed/removable drive discovery and NTFS check.
- `src/build.blood` - MFT build, directory-walk fallback, `build_index`.
- `src/update.blood` - USN update merge, name-arena compaction, `update_index`.
- `src/store.blood` - BRIX v2 index file save/load under
  `%LOCALAPPDATA%\Bloodroot\index\<drive>.bri` (override the state directory
  with `BLOODROOT_STATE_DIR`).
- `src/cli.blood` - argument parsing, usage and dispatch.
- `src/commands.blood` - `build`, `search`, `info`, `update`, `watch`, `verify`
  plus elevation wrappers.
- `src/tests.blood` - parser, indexing, update-merge, compaction and totals tests;
  `service_tests.blood` adds filters/content/multi-drive/drive-detection tests.
- `native/win_list.c` - `FILE_ID_BOTH_DIR_INFO` batch lister (local copy shared
  with the app's scanner).
- `native/ntfs.h`, `native/ntfs_volume.c`, `native/ntfs_record.c`,
  `native/ntfs_usn.c` - read-only NTFS volume handle, MFT record parser
  (fixups, attributes, data runs, all `$FILE_NAME` names) and USN journal reader.
- `native/win_ipc.c`, `native/win_admin.c` - named-pipe transport with a
  per-user DACL, Medium integrity label and remote-client rejection; UAC
  elevation, drive type/filesystem and executable path helpers.

## Safety

The volume handle is opened with `GENERIC_READ` only; nothing writes to the
disk. Every NTFS record, attribute, data run and USN entry is length-checked
before use; malformed input fails the call and the directory walker remains
the fallback. The MFT/USN path needs NTFS and elevation; `--walk` needs
neither. The search pipe binds no TCP port, rejects remote clients and grants
access only to the logged-in user, SYSTEM and Administrators. Content search
is read-only and bounded per file/query; regex uses a bounded-backtracking
engine with a step cap so a pathological pattern cannot hang the service.

Hard links: every non-DOS `$FILE_NAME` of a record is indexed. The primary
name counts bytes once (files, folders, bytes stats) and extra names are
link entries carrying the real size, searchable without double counting.

## Build and test

From `extensions/index`:

```powershell
blood check
blood lint
blood test
blood build bloodroot_index.main -o ..\..\dist\bloodroot-index.exe
```

