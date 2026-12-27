#include <windows.h>
#include <winreg.h>
#include <dbghelp.h>
#include <urlmon.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define BROOT_HOOK_CONFIG_MAGIC 0x4B485242u
#define BROOT_HOOK_CONFIG_VERSION 1u
#define BROOT_HOOK_DLL_RESOURCE 101u

typedef struct BloodrootHookConfigLocal {
    uint32_t magic;
    uint32_t version;
    uint32_t timestamp;
    uint32_t image_size;
    uint64_t rva_get_size;
    uint64_t rva_prepare;
    uint64_t rva_do;
    uint64_t rva_item_get;
    uint64_t rva_get_item_prop;
} BloodrootHookConfigLocal;

typedef struct BloodrootHookStartRequestLocal {
    uint32_t watcher_pid;
    uint32_t reserved;
    wchar_t config_path[1024];
} BloodrootHookStartRequestLocal;

static wchar_t* utf8_to_wide(const char* text, size_t len) {
    if (!text || len == 0u) return NULL;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, (int)len, NULL, 0);
    if (n <= 0) return NULL;
    wchar_t* out = (wchar_t*)malloc(((size_t)n + 1u) * sizeof(wchar_t));
    if (!out) return NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, (int)len, out, n) <= 0) {
        free(out);
        return NULL;
    }
    out[n] = 0;
    for (int i = 0; i < n; ++i) if (out[i] == L'/') out[i] = L'\\';
    return out;
}

static int ensure_dir(const wchar_t* path) {
    if (!path || !path[0]) return 0;
    int rc = SHCreateDirectoryExW(NULL, path, NULL);
    return rc == ERROR_SUCCESS || rc == ERROR_ALREADY_EXISTS || rc == ERROR_FILE_EXISTS;
}

static int join_path(wchar_t* out, size_t cap, const wchar_t* a, const wchar_t* b) {
    if (!out || !a || !b || !cap) return 0;
    int n = _snwprintf_s(out, cap, _TRUNCATE, L"%s\\%s", a, b);
    return n >= 0;
}

static int file_exists_nonempty(const wchar_t* path) {
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data)) return 0;
    if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return 0;
    return data.nFileSizeHigh != 0 || data.nFileSizeLow != 0;
}

static int read_storage_info(wchar_t* dll_path, size_t dll_cap, wchar_t* pdb_name, size_t pdb_cap,
                             wchar_t* guid_age, size_t guid_cap, uint32_t* timestamp, uint32_t* image_size) {
    wchar_t sys[1024];
    UINT n = GetSystemDirectoryW(sys, 1024);
    if (n == 0 || n >= 1024u) return 0;
    if (!join_path(dll_path, dll_cap, sys, L"windows.storage.dll")) return 0;
    HANDLE file = CreateFileW(dll_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return 0;
    HANDLE map = CreateFileMappingW(file, NULL, PAGE_READONLY, 0, 0, NULL);
    if (!map) { CloseHandle(file); return 0; }
    const unsigned char* data = (const unsigned char*)MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0);
    if (!data) { CloseHandle(map); CloseHandle(file); return 0; }
    DWORD size = GetFileSize(file, NULL);
    int ok = 0;
    do {
        if (size < 0x100u || data[0] != 'M' || data[1] != 'Z') break;
        uint32_t pe_off = *(const uint32_t*)(data + 0x3c);
        if (pe_off + 0xa8u > size || memcmp(data + pe_off, "PE\0\0", 4) != 0) break;
        const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(data + pe_off);
        if (nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) break;
        *timestamp = nt->FileHeader.TimeDateStamp;
        *image_size = nt->OptionalHeader.SizeOfImage;
        uint32_t debug_rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG].VirtualAddress;
        uint32_t debug_size = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG].Size;
        if (!debug_rva || debug_size < sizeof(IMAGE_DEBUG_DIRECTORY)) break;
        uint32_t sec_off = pe_off + 24u + nt->FileHeader.SizeOfOptionalHeader;
        uint32_t dbg_off = 0;
        for (uint16_t i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
            const IMAGE_SECTION_HEADER* sh = (const IMAGE_SECTION_HEADER*)(data + sec_off + (uint32_t)i * sizeof(IMAGE_SECTION_HEADER));
            uint32_t span = sh->Misc.VirtualSize > sh->SizeOfRawData ? sh->Misc.VirtualSize : sh->SizeOfRawData;
            if (debug_rva >= sh->VirtualAddress && debug_rva < sh->VirtualAddress + span) {
                dbg_off = sh->PointerToRawData + (debug_rva - sh->VirtualAddress);
                break;
            }
        }
        if (!dbg_off) break;
        const IMAGE_DEBUG_DIRECTORY* debug = (const IMAGE_DEBUG_DIRECTORY*)(data + dbg_off);
        uint32_t count = debug_size / sizeof(IMAGE_DEBUG_DIRECTORY);
        for (uint32_t i = 0; i < count; ++i) {
            if (debug[i].Type != IMAGE_DEBUG_TYPE_CODEVIEW) continue;
            const unsigned char* cv = data + debug[i].PointerToRawData;
            if (debug[i].SizeOfData < 28u || debug[i].PointerToRawData + debug[i].SizeOfData > size) continue;
            if (memcmp(cv, "RSDS", 4) != 0) continue;
            const GUID* guid = (const GUID*)(cv + 4);
            uint32_t age = *(const uint32_t*)(cv + 20);
            const char* raw_pdb = (const char*)(cv + 24);
            size_t raw_len = strnlen(raw_pdb, debug[i].SizeOfData - 24u);
            if (raw_len == 0 || raw_len >= 200u) continue;
            const char* base_name = strrchr(raw_pdb, '\\');
            base_name = base_name ? base_name + 1 : raw_pdb;
            MultiByteToWideChar(CP_UTF8, 0, base_name, -1, pdb_name, (int)pdb_cap);
            _snwprintf_s(guid_age, guid_cap, _TRUNCATE,
                L"%08X%04X%04X%02X%02X%02X%02X%02X%02X%02X%02X%X",
                guid->Data1, guid->Data2, guid->Data3,
                guid->Data4[0], guid->Data4[1], guid->Data4[2], guid->Data4[3],
                guid->Data4[4], guid->Data4[5], guid->Data4[6], guid->Data4[7], age);
            ok = 1;
            break;
        }
    } while (0);
    UnmapViewOfFile(data);
    CloseHandle(map);
    CloseHandle(file);
    return ok;
}

static int ensure_pdb(const wchar_t* state_dir, const wchar_t* pdb_name, const wchar_t* guid_age,
                      wchar_t* pdb_path, size_t pdb_cap) {
    wchar_t symbols[1024], pdb_dir[1024], guid_dir[1024];
    if (!join_path(symbols, 1024, state_dir, L"symbols")) return 0;
    if (!join_path(pdb_dir, 1024, symbols, pdb_name)) return 0;
    if (!join_path(guid_dir, 1024, pdb_dir, guid_age)) return 0;
    if (!ensure_dir(guid_dir)) return 0;
    if (!join_path(pdb_path, pdb_cap, guid_dir, pdb_name)) return 0;
    if (file_exists_nonempty(pdb_path)) return 1;
    wchar_t url[1024], tmp[1200];
    if (_snwprintf_s(url, 1024, _TRUNCATE,
            L"https://msdl.microsoft.com/download/symbols/%ls/%ls/%ls", pdb_name, guid_age, pdb_name) < 0) return 0;
    if (_snwprintf_s(tmp, 1200, _TRUNCATE, L"%ls.part", pdb_path) < 0) return 0;
    DeleteFileW(tmp);
    HRESULT hr = URLDownloadToFileW(NULL, url, tmp, 0, NULL);
    if (FAILED(hr) || !file_exists_nonempty(tmp)) {
        DeleteFileW(tmp);
        return 0;
    }
    if (!MoveFileExW(tmp, pdb_path, MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp);
        return 0;
    }
    return 1;
}

static int read_hook_config(const wchar_t* path, BloodrootHookConfigLocal* cfg) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return 0;
    DWORD got = 0;
    BOOL ok = ReadFile(file, cfg, sizeof(*cfg), &got, NULL);
    CloseHandle(file);
    return ok && got == sizeof(*cfg) && cfg->magic == BROOT_HOOK_CONFIG_MAGIC &&
           cfg->version == BROOT_HOOK_CONFIG_VERSION && cfg->rva_get_size != 0u &&
           cfg->rva_prepare != 0u && cfg->rva_do != 0u && cfg->rva_item_get != 0u &&
           cfg->rva_get_item_prop != 0u;
}

// A cached hook-config.bin is valid as long as it names the installed
// windows.storage.dll. Skipping symbol loading here keeps repeat toggles fast;
// only a first enable or a Windows update needs the PDB download.
static int hook_config_current(const wchar_t* config_path) {
    wchar_t dll_path[1024], pdb_name[256] = {0}, guid_age[128] = {0};
    uint32_t timestamp = 0, image_size = 0;
    if (!read_storage_info(dll_path, 1024, pdb_name, 256, guid_age, 128, &timestamp, &image_size)) return 0;
    BloodrootHookConfigLocal cfg;
    if (!read_hook_config(config_path, &cfg)) return 0;
    return cfg.timestamp == timestamp && cfg.image_size == image_size;
}

static int resolve_symbol(HANDLE process, HMODULE module, const wchar_t* name, uint64_t* rva) {
    wchar_t buf[sizeof(SYMBOL_INFOW) + 4096];
    memset(buf, 0, sizeof(buf));
    PSYMBOL_INFOW sym = (PSYMBOL_INFOW)buf;
    sym->SizeOfStruct = sizeof(SYMBOL_INFOW);
    sym->MaxNameLen = 2048;
    if (!SymFromNameW(process, name, sym)) return 0;
    if ((uint64_t)sym->Address < (uint64_t)module) return 0;
    *rva = (uint64_t)sym->Address - (uint64_t)module;
    return *rva != 0;
}

int __declspec(dllexport) bloodroot_explorer_extract_dll(const char* path_utf8, size_t path_len) {
    wchar_t* path = utf8_to_wide(path_utf8, path_len);
    if (!path) return 0;
    int ok = 0;
    HRSRC res = FindResourceW(NULL, MAKEINTRESOURCEW(BROOT_HOOK_DLL_RESOURCE), MAKEINTRESOURCEW(10));
    if (res) {
        DWORD size = SizeofResource(NULL, res);
        HGLOBAL handle = LoadResource(NULL, res);
        const void* data = handle ? LockResource(handle) : NULL;
        if (data && size > 0) {
            HANDLE existing = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (existing != INVALID_HANDLE_VALUE) {
                DWORD existing_size = GetFileSize(existing, NULL);
                int same = existing_size == size;
                if (same && size > 0) {
                    unsigned char* buffer = (unsigned char*)malloc(size);
                    if (buffer) {
                        DWORD got = 0;
                        if (!ReadFile(existing, buffer, size, &got, NULL) || got != size || memcmp(buffer, data, size) != 0) same = 0;
                        free(buffer);
                    } else same = 0;
                }
                CloseHandle(existing);
                if (same) { free(path); return 1; }
            }
            wchar_t tmp[1200];
            wchar_t parent[1200];
            wcsncpy_s(parent, 1200, path, _TRUNCATE);
            wchar_t* slash = wcsrchr(parent, L'\\');
            if (slash) { *slash = 0; ensure_dir(parent); }
            if (_snwprintf_s(tmp, 1200, _TRUNCATE, L"%ls.tmp", path) >= 0) {
                HANDLE file = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
                if (file != INVALID_HANDLE_VALUE) {
                    DWORD written = 0;
                    BOOL wrote = WriteFile(file, data, size, &written, NULL);
                    CloseHandle(file);
                    if (wrote && written == size) {
                        if (MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING)) {
                            ok = 1;
                        } else {
                            // A loaded hook DLL cannot be overwritten, but Windows
                            // allows renaming it aside so the new version can be
                            // placed without restarting Explorer first.
                            wchar_t old[1300];
                            if (_snwprintf_s(old, 1300, _TRUNCATE, L"%ls.old", path) >= 0) {
                                MoveFileExW(path, old, MOVEFILE_REPLACE_EXISTING);
                                if (MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING)) ok = 1;
                            }
                        }
                    }
                    if (!ok) DeleteFileW(tmp);
                }
            }
        }
    }
    free(path);
    return ok;
}

int __declspec(dllexport) bloodroot_explorer_prepare(const char* state_dir_utf8, size_t state_len) {
    wchar_t* state = utf8_to_wide(state_dir_utf8, state_len);
    if (!state) return 0;
    int result = 0;
    wchar_t dll_path[1024], pdb_name[256] = {0}, guid_age[128] = {0};
    uint32_t timestamp = 0, image_size = 0;
    wchar_t explorer_dir[1024], config_path[1200], pdb_path[1400];
    if (!join_path(explorer_dir, 1024, state, L"ExplorerColumn")) goto done;
    if (!join_path(config_path, 1200, explorer_dir, L"hook-config.bin")) goto done;
    if (hook_config_current(config_path)) { result = 1; goto done; }
    if (!read_storage_info(dll_path, 1024, pdb_name, 256, guid_age, 128, &timestamp, &image_size)) goto done;
    if (!ensure_pdb(state, pdb_name, guid_age, pdb_path, 1400)) goto done;
    HMODULE mod = LoadLibraryExW(dll_path, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!mod) goto done;
    BOOL sym_ok = SymInitializeW(GetCurrentProcess(), NULL, FALSE);
    if (sym_ok) {
        SymSetOptions(SYMOPT_UNDNAME | SYMOPT_FAIL_CRITICAL_ERRORS);
        if (SymLoadModuleExW(GetCurrentProcess(), NULL, pdb_path, L"windows.storage.dll", (DWORD64)mod, 0, NULL, 0)) {
            BloodrootHookConfigLocal cfg;
            memset(&cfg, 0, sizeof(cfg));
            cfg.magic = BROOT_HOOK_CONFIG_MAGIC;
            cfg.version = BROOT_HOOK_CONFIG_VERSION;
            cfg.timestamp = timestamp;
            cfg.image_size = image_size;
            result = resolve_symbol(GetCurrentProcess(), mod, L"CFSFolder::_GetSize", &cfg.rva_get_size) &&
                     resolve_symbol(GetCurrentProcess(), mod, L"CRecursiveFolderOperation::Prepare", &cfg.rva_prepare) &&
                     resolve_symbol(GetCurrentProcess(), mod, L"CRecursiveFolderOperation::Do", &cfg.rva_do) &&
                     resolve_symbol(GetCurrentProcess(), mod, L"CDefCollection::Item_GetValue", &cfg.rva_item_get) &&
                     resolve_symbol(GetCurrentProcess(), mod, L"CDefCollection::_GetItemProperty", &cfg.rva_get_item_prop);
            if (result && ensure_dir(explorer_dir)) {
                wchar_t tmp[1400];
                if (_snwprintf_s(tmp, 1400, _TRUNCATE, L"%ls.tmp", config_path) >= 0) {
                    HANDLE file = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
                    if (file != INVALID_HANDLE_VALUE) {
                        DWORD written = 0;
                        BOOL wrote = WriteFile(file, &cfg, sizeof(cfg), &written, NULL);
                        CloseHandle(file);
                        if (wrote && written == sizeof(cfg) && MoveFileExW(tmp, config_path, MOVEFILE_REPLACE_EXISTING)) result = 1;
                        else { DeleteFileW(tmp); result = 0; }
                    } else result = 0;
                } else result = 0;
            } else result = 0;
        }
        SymCleanup(GetCurrentProcess());
    }
    FreeLibrary(mod);
done:
    free(state);
    return result;
}

static uint64_t module_base_for(DWORD pid, const wchar_t* module_name) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32W entry;
    entry.dwSize = sizeof(entry);
    uint64_t base = 0;
    if (Module32FirstW(snap, &entry)) {
        do {
            if (_wcsicmp(entry.szModule, module_name) == 0) { base = (uint64_t)entry.modBaseAddr; break; }
        } while (Module32NextW(snap, &entry));
    }
    CloseHandle(snap);
    return base;
}

static int remote_load_library(HANDLE process, const wchar_t* dll_path) {
    size_t bytes = (wcslen(dll_path) + 1u) * sizeof(wchar_t);
    void* remote = VirtualAllocEx(process, NULL, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) return 0;
    int ok = 0;
    if (WriteProcessMemory(process, remote, dll_path, bytes, NULL)) {
        HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
        FARPROC load = kernel ? GetProcAddress(kernel, "LoadLibraryW") : NULL;
        if (load) {
            HANDLE thread = CreateRemoteThread(process, NULL, 0, (LPTHREAD_START_ROUTINE)load, remote, 0, NULL);
            if (thread) {
                WaitForSingleObject(thread, 5000);
                CloseHandle(thread);
                ok = 1;
            }
        }
    }
    VirtualFreeEx(process, remote, 0, MEM_RELEASE);
    return ok;
}

static int remote_start_hook(HANDLE process, DWORD pid, uint64_t export_rva, const wchar_t* config_path) {
    BloodrootHookStartRequestLocal* local = (BloodrootHookStartRequestLocal*)calloc(1, sizeof(BloodrootHookStartRequestLocal));
    if (!local) return 0;
    local->watcher_pid = GetCurrentProcessId();
    wcsncpy_s(local->config_path, 1024, config_path, _TRUNCATE);
    void* remote = VirtualAllocEx(process, NULL, sizeof(*local), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    int ok = 0;
    if (remote && WriteProcessMemory(process, remote, local, sizeof(*local), NULL)) {
        uint64_t base = module_base_for(pid, L"BloodrootExplorerHook.dll");
        if (base) {
            HANDLE thread = CreateRemoteThread(process, NULL, 0,
                (LPTHREAD_START_ROUTINE)(uintptr_t)(base + export_rva), remote, 0, NULL);
            if (thread) {
                WaitForSingleObject(thread, 5000);
                DWORD code = 0;
                if (GetExitCodeThread(thread, &code) && code == 1u) ok = 1;
                CloseHandle(thread);
            }
        }
    }
    if (remote) VirtualFreeEx(process, remote, 0, MEM_RELEASE);
    free(local);
    return ok;
}

int __declspec(dllexport) bloodroot_explorer_inject(const char* state_dir_utf8, size_t state_len) {
    static DWORD handled[128] = {0};
    static int handled_count = 0;
    wchar_t* state = utf8_to_wide(state_dir_utf8, state_len);
    if (!state) return 0;
    wchar_t explorer_dir[1024], dll_path[1200], config_path[1200];
    int ok = 0;
    if (!join_path(explorer_dir, 1024, state, L"ExplorerColumn")) goto done;
    if (!join_path(dll_path, 1200, explorer_dir, L"BloodrootExplorerHook.dll")) goto done;
    if (!join_path(config_path, 1200, explorer_dir, L"hook-config.bin")) goto done;
    if (!file_exists_nonempty(dll_path) || !file_exists_nonempty(config_path)) goto done;

    HMODULE local = LoadLibraryW(dll_path);
    uint64_t export_rva = 0;
    if (local) {
        FARPROC start = GetProcAddress(local, "BloodrootHookStart");
        if (start) export_rva = (uint64_t)(uintptr_t)start - (uint64_t)(uintptr_t)local;
        FreeLibrary(local);
    }
    if (!export_rva) goto done;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) goto done;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"explorer.exe") != 0) continue;
            DWORD pid = pe.th32ProcessID;
            int already = 0;
            for (int i = 0; i < handled_count; ++i) if (handled[i] == pid) { already = 1; break; }
            if (already) { ok++; continue; }
            HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_VM_OPERATION | PROCESS_VM_WRITE |
                                         PROCESS_VM_READ | PROCESS_QUERY_INFORMATION | SYNCHRONIZE, FALSE, pid);
            if (!process) continue;
            if (!module_base_for(pid, L"BloodrootExplorerHook.dll")) remote_load_library(process, dll_path);
            WaitForSingleObject(process, 0);
            if (module_base_for(pid, L"BloodrootExplorerHook.dll") &&
                remote_start_hook(process, pid, export_rva, config_path)) {
                if (handled_count < 128) handled[handled_count++] = pid;
                ok++;
            }
            CloseHandle(process);
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
done:
    free(state);
    return ok;
}

int __declspec(dllexport) bloodroot_explorer_set_autostart(int enable) {
    wchar_t exe[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(NULL, exe, (DWORD)(sizeof(exe) / sizeof(wchar_t)));
    if (n == 0 || n >= sizeof(exe) / sizeof(wchar_t)) return 0;
    for (wchar_t* p = exe; *p; ++p) if (*p == L'/') *p = L'\\';
    HKEY key = NULL;
    int ok = 0;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, NULL, 0,
                        KEY_SET_VALUE | KEY_QUERY_VALUE, NULL, &key, NULL) == ERROR_SUCCESS) {
        if (enable) {
            wchar_t command[4096];
            if (_snwprintf_s(command, 4096, _TRUNCATE, L"\"%ls\" explorer-column watch", exe) >= 0) {
                DWORD bytes = (DWORD)((wcslen(command) + 1u) * sizeof(wchar_t));
                ok = RegSetValueExW(key, L"BloodrootExplorerColumn", 0, REG_SZ,
                                    (const BYTE*)command, bytes) == ERROR_SUCCESS;
            }
        } else {
            LONG rc = RegDeleteValueW(key, L"BloodrootExplorerColumn");
            ok = rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND;
        }
        RegCloseKey(key);
    }
    return ok;
}

static HANDLE g_watch_mutex = NULL;

int __declspec(dllexport) bloodroot_explorer_watch_begin(void) {
    if (g_watch_mutex) return 1;
    HANDLE mutex = CreateMutexW(NULL, TRUE, L"Local\\BloodrootExplorerColumnWatcher");
    if (!mutex) return 0;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        return 0;
    }
    g_watch_mutex = mutex;
    return 1;
}

void __declspec(dllexport) bloodroot_explorer_watch_end(void) {
    if (g_watch_mutex) {
        ReleaseMutex(g_watch_mutex);
        CloseHandle(g_watch_mutex);
        g_watch_mutex = NULL;
    }
}

int __declspec(dllexport) bloodroot_explorer_autostart_enabled(void) {
    HKEY key = NULL;
    int enabled = 0;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS) {
        wchar_t value[4096];
        DWORD bytes = sizeof(value);
        DWORD type = 0;
        if (RegQueryValueExW(key, L"BloodrootExplorerColumn", NULL, &type, (LPBYTE)value, &bytes) == ERROR_SUCCESS && type == REG_SZ) {
            enabled = 1;
        }
        RegCloseKey(key);
    }
    return enabled;
}

int __declspec(dllexport) bloodroot_explorer_watch_running(void) {
    HANDLE mutex = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\BloodrootExplorerColumnWatcher");
    if (!mutex) return 0;
    CloseHandle(mutex);
    return 1;
}

