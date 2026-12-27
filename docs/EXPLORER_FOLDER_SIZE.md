# Explorer folder-size opt-in

## Goal

Bloodroot can optionally show folder sizes in Windows Explorer's native **Size**
column. The feature is off by default, lives inside Bloodroot's Settings, and is
installed per user without administrator rights, HKLM writes or changes to
Windows system files.

## How it works

- **Embedded hook DLL.** `scripts/build-explorer-hook.ps1` compiles
  `native/explorer_hook/hook_dll.cpp` and MinHook (BSD-2-Clause) into
  `dist\BloodrootExplorerHook.dll`. `scripts/postbuild.py` embeds that DLL in
  `bloodroot.exe` as an RCDATA resource; it is extracted on opt-in to
  `%LOCALAPPDATA%\Bloodroot\ExplorerColumn\BloodrootExplorerHook.dll`.
- **Symbol configuration.** `native/win_explorer.c` reads the CodeView debug
  identity from `System32\windows.storage.dll`, downloads the matching
  Microsoft public PDB once from `msdl.microsoft.com` into
  `%LOCALAPPDATA%\Bloodroot\symbols`, and resolves the five internal
  functions used for folder sizes into `hook-config.bin`. The hook validates
  the loaded `windows.storage.dll` timestamp and image size against that
  configuration before installing any detour.
- **Fast repeat toggles.** Before loading symbols, Bloodroot checks whether an
  existing `hook-config.bin` already matches the installed
  `windows.storage.dll` timestamp and image size. Matching configs skip the
  PDB load, so only the first enable or a Windows update needs the longer
  preparation. The Settings card notes that first-time setup can take a few
  seconds while symbols download.
- **Per-user watcher.** Enabling starts a hidden `bloodroot.exe
  explorer-column watch` process and registers a per-user HKCU Run entry
  (`BloodrootExplorerColumn`). The watcher injects the DLL only into
  `explorer.exe` processes that lack it and re-injects after Explorer restarts.
  Its mutex keeps one watcher per session. The hook DLL's control thread
  disables all detours when the watcher exits.
- **Bounded folder calculation.** The hook answers Explorer after the original
  size lookup leaves a folder's size empty. Cache misses enqueue the folder and
  return empty immediately; a low-priority worker computes its recursive
  logical file size asynchronously (no network paths, no reparse points,
  bounded queue, cache and directory depth), caches it for 60 s (failure 2 s),
  and asks Explorer to refresh the item/directory. Explorer never waits for a
  recursive walk on its UI thread.
- **Clean disable.** Turning the switch off removes the HKCU Run entry, asks the
  watcher to exit and its DLL disables the detours in running Explorer
  processes. The loaded DLL stays inert until Explorer restarts. Existing
  Explorer windows need no restart; press F5 if a displayed size has not
  refreshed yet. No user files are modified.

## Safety boundaries

- Per-user only; no administrator prompt, no HKLM writes, no system-file or
  registry-class changes.
- Opt-in only and reversible from Bloodroot Settings (or
  `bloodroot explorer-column disable`). The uninstaller also calls disable.
- Module identity is checked before hooking. If Windows updated
  `windows.storage.dll` and the symbols/config are stale, the hook refuses to
  install and sizes remain empty rather than patching unknown code.
- Public PDB files (~28 MB) are downloaded from Microsoft on first enable and
  after Windows updates; only the PDB address data leaves the network, never
  file names or folder sizes.
- The hook is an in-process Explorer modification. Windows 11 has no supported
  API for a global recursive folder-size column, so this is opt-in hooking and
  some security products may warn about the injected module. The hook targets
  Windows 11 x64 and is revalidated against the current Windows build; Windows
  10 is not a supported target for this opt-in.

## Commands

```powershell
bloodroot explorer-column enable
bloodroot explorer-column disable
bloodroot explorer-column status
bloodroot explorer-column prepare   # extract/resolve symbols without enabling
```

## What is still not included

Replacing Explorer's search box with Bloodroot is a separate Shell namespace /
search protocol project and is not part of this opt-in. Outline and Bloodroot
Index search remain available inside the app.

## Verification

- Live Windows 11 check: enabled from Bloodroot Settings; `bloodroot.exe
  explorer-column watch` started; hook DLL loaded into existing and newly
  started `explorer.exe` processes.
- Live Explorer Details view on a disposable fixture showed `BigFolder 2.00 MB`
  and `SmallFolder 8.00 KB` in the native Size column without restarting
  Explorer.
- Toggle off removed the HKCU Run entry, stopped the watcher, and after F5 the
  folder Size cells returned to their normal blank values while Explorer stayed
  running. Re-enabling in the same Explorer process restored the sizes.
