# Bloodroot Index

Optional extension app for [Bloodroot](../../README.md): an Everything-style,
read-only NTFS index written in Blood. It is its own project inside the
repository (`package.blood`, `src/`, `native/`), depends only on `std`, and
builds as `bloodroot-index.exe`.

## Commands

```powershell
# read-only MFT build (needs an elevated Administrator terminal)
bloodroot-index.exe build C:
# same index through the bulk directory lister, no elevation, slower
bloodroot-index.exe build C: --walk
bloodroot-index.exe search C: report --limit 20
bloodroot-index.exe update C:
bloodroot-index.exe watch C: --interval 2000
bloodroot-index.exe info C:
bloodroot-index.exe verify C:
```

`verify` compares the index totals of every top-level folder with a real
directory walk and reports `MISMATCH` or `MISSING` (exit code 1).

## Layout

- `src/sys.blood` - FFI bindings: `WinListSys` (bulk lister) and `NtfsSys`
  (MFT/USN helpers), with the `list_dir` wrapper.
- `src/util.blood` - size/count formatting, path joining, millisecond clock.
- `src/model.blood` - `IndexEntry`, `NtfsIndex`, path resolution, search,
  top-level totals, summary.
- `src/build.blood` - MFT build, directory-walk fallback, `build_index`.
- `src/update.blood` - USN update merge, name-arena compaction, `update_index`.
- `src/store.blood` - BRIX v2 index file save/load under
  `%LOCALAPPDATA%\Bloodroot\index\<drive>.bri` (override the state directory
  with `BLOODROOT_STATE_DIR`).
- `src/cli.blood` - argument parsing, usage and dispatch.
- `src/commands.blood` - `build`, `search`, `info`, `update`, `watch`, `verify`.
- `src/tests.blood` - parser, indexing, update-merge, compaction and totals tests.
- `native/win_list.c` - `FILE_ID_BOTH_DIR_INFO` batch lister (local copy shared
  with the app's scanner).
- `native/ntfs.h`, `native/ntfs_volume.c`, `native/ntfs_record.c`,
  `native/ntfs_usn.c` - read-only NTFS volume handle, MFT record parser
  (fixups, attributes, data runs, all `$FILE_NAME` names) and USN journal reader.

## Safety

The volume handle is opened with `GENERIC_READ` only; nothing writes to the
disk. Every NTFS record, attribute, data run and USN entry is length-checked
before use; malformed input fails the call and the directory walker remains
the fallback. The MFT/USN path needs NTFS and elevation; `--walk` needs
neither.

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

