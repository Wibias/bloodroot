// native/win_admin.c - Windows elevation, drive and filesystem queries used
// by the Index service and its installer.

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdint.h>
#include <stdlib.h>

int32_t bloodroot_admin_elevated(void) {
    HANDLE token = NULL;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return 0;
    TOKEN_ELEVATION elevation;
    DWORD len = 0u;
    BOOL ok = GetTokenInformation(token, TokenElevation, &elevation, (DWORD)sizeof(elevation), &len);
    CloseHandle(token);
    return (ok && elevation.TokenIsElevated != 0u) ? 1 : 0;
}

// Large scans keep their finished tree in a file-backed mapping. After the
// worker has walked it to build findings, return those clean cache pages to
// the OS standby list instead of leaving hundreds of MB resident while idle.
int32_t bloodroot_admin_trim_working_set(void) {
    if (!SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1)) {
        return -(int32_t)GetLastError();
    }
    return 0;
}

static wchar_t* bloodroot_wide(const uint16_t* text, size_t len);
int32_t bloodroot_volume_fs(const uint16_t* path, size_t len, uint8_t* out, size_t cap);

// Move one file or folder to the Windows Recycle Bin without spawning a
// PowerShell process. Returns 0 on success, otherwise a shell error code.
int32_t bloodroot_recycle_path(const uint16_t* path, size_t path_len) {
    wchar_t* wpath = bloodroot_wide(path, path_len);
    if (!wpath) return -1;
    for (wchar_t* p = wpath; *p; ++p) { if (*p == L'/') *p = L'\\'; }
    size_t n = 0u;
    while (wpath[n]) n++;
    wchar_t* from = (wchar_t*)malloc((n + 2u) * sizeof(wchar_t));
    if (!from) { free(wpath); return -1; }
    memcpy(from, wpath, (n + 1u) * sizeof(wchar_t));
    from[n + 1u] = 0;
    SHFILEOPSTRUCTW op;
    memset(&op, 0, sizeof(op));
    op.wFunc = FO_DELETE;
    op.pFrom = from;
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    int rc = SHFileOperationW(&op);
    int32_t out = (rc == 0 && !op.fAnyOperationsAborted) ? 0 : (rc != 0 ? rc : -2);
    free(from);
    free(wpath);
    return out;
}

static wchar_t* bloodroot_wide(const uint16_t* text, size_t len) {
    wchar_t* out = (wchar_t*)malloc((len + 1u) * sizeof(wchar_t));
    if (!out) return NULL;
    for (size_t i = 0u; i < len; i++) out[i] = (wchar_t)text[i];
    out[len] = 0;
    return out;
}

// Runs exe with params through the UAC "runas" verb, waits for it and
// returns its exit code (>= 0) or -GetLastError() when launch/UAC failed.
int32_t bloodroot_admin_runas(const uint16_t* exe, size_t exe_len, const uint16_t* params, size_t params_len) {
    wchar_t* wexe = bloodroot_wide(exe, exe_len);
    wchar_t* wparams = bloodroot_wide(params, params_len);
    if (!wexe || !wparams) { free(wexe); free(wparams); return -(int32_t)ERROR_NOT_ENOUGH_MEMORY; }
    SHELLEXECUTEINFOW sei;
    for (size_t i = 0u; i < sizeof(sei); i++) ((uint8_t*)&sei)[i] = 0u;
    sei.cbSize = (DWORD)sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = wexe;
    sei.lpParameters = params_len > 0u ? wparams : NULL;
    sei.nShow = SW_SHOWNORMAL;
    int32_t result = 0;
    if (!ShellExecuteExW(&sei)) {
        DWORD err = GetLastError();
        result = -(int32_t)(err ? err : 1u);
    } else if (sei.hProcess != NULL) {
        WaitForSingleObject(sei.hProcess, INFINITE);
        DWORD code = 1u;
        if (GetExitCodeProcess(sei.hProcess, &code)) result = (int32_t)code;
        else result = -(int32_t)GetLastError();
        CloseHandle(sei.hProcess);
    }
    free(wexe);
    free(wparams);
    return result;
}

int32_t bloodroot_ipc_elevated(void) {
    return bloodroot_admin_elevated();
}

int32_t bloodroot_ipc_runas(const uint16_t* exe, size_t exe_len, const uint16_t* params, size_t params_len) {
    return bloodroot_admin_runas(exe, exe_len, params, params_len);
}

int32_t bloodroot_ipc_volume_fs(const uint16_t* path, size_t len, uint8_t* out, size_t cap) {
    return bloodroot_volume_fs(path, len, out, cap);
}

int32_t bloodroot_ipc_env_set(const uint16_t* name, size_t nlen, const uint16_t* value, size_t vlen) {
    wchar_t* wn = bloodroot_wide(name, nlen);
    wchar_t* wv = bloodroot_wide(value, vlen);
    if (!wn || !wv) { free(wn); free(wv); return 0; }
    BOOL ok = SetEnvironmentVariableW(wn, wv);
    free(wn); free(wv);
    return ok ? 1 : 0;
}

int64_t bloodroot_ipc_spawn_as(const uint16_t* exe, size_t exe_len, const uint16_t* params, size_t params_len) {
    wchar_t* wexe = bloodroot_wide(exe, exe_len);
    wchar_t* wparams = bloodroot_wide(params, params_len);
    if (!wexe || !wparams) { free(wexe); free(wparams); return -(int64_t)ERROR_NOT_ENOUGH_MEMORY; }
    SHELLEXECUTEINFOW sei;
    for (size_t i = 0u; i < sizeof(sei); i++) ((uint8_t*)&sei)[i] = 0u;
    sei.cbSize = (DWORD)sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = wexe;
    sei.lpParameters = params_len > 0u ? wparams : NULL;
    sei.nShow = SW_HIDE;
    int64_t result = 0;
    if (!ShellExecuteExW(&sei)) {
        DWORD err = GetLastError();
        result = -(int64_t)(err ? err : 1u);
    } else if (sei.hProcess == NULL) {
        result = -(int64_t)ERROR_GEN_FAILURE;
    } else {
        result = (int64_t)(uintptr_t)sei.hProcess;
    }
    free(wexe);
    free(wparams);
    return result;
}

int32_t bloodroot_ipc_wait_handle(int64_t handle, int32_t timeout_ms) {
    if (handle <= 0) return -1;
    DWORD r = WaitForSingleObject((HANDLE)(uintptr_t)handle, timeout_ms < 0 ? INFINITE : (DWORD)timeout_ms);
    return r == WAIT_OBJECT_0 ? 1 : (r == WAIT_TIMEOUT ? 0 : -1);
}

int32_t bloodroot_ipc_exit_handle(int64_t handle) {
    if (handle <= 0) return -1;
    DWORD code = 1u;
    if (!GetExitCodeProcess((HANDLE)(uintptr_t)handle, &code)) return -1;
    return (int32_t)code;
}

int32_t bloodroot_ipc_close_handle(int64_t handle) {
    if (handle <= 0) return 0;
    return CloseHandle((HANDLE)(uintptr_t)handle) ? 0 : -1;
}

int32_t bloodroot_drive_type(const uint16_t* path, size_t len) {
    wchar_t* wpath = bloodroot_wide(path, len);
    if (!wpath) return 0;
    int32_t kind = (int32_t)GetDriveTypeW(wpath);
    free(wpath);
    return kind;
}

// Writes the UTF-8 filesystem name (for example "NTFS") into out.
// Returns the byte length, or -1 when the volume cannot be queried.
int32_t bloodroot_volume_fs(const uint16_t* path, size_t len, uint8_t* out, size_t cap) {
    wchar_t* wpath = bloodroot_wide(path, len);
    if (!wpath) return -1;
    wchar_t name[64];
    BOOL ok = GetVolumeInformationW(wpath, NULL, 0u, NULL, NULL, NULL, name, 64u);
    free(wpath);
    if (!ok || cap == 0u) return -1;
    int n = WideCharToMultiByte(CP_UTF8, 0, name, -1, (char*)out, (int)cap, NULL, NULL);
    if (n <= 0) return -1;
    return n - 1;
}

// Writes the full UTF-8 path of this executable into out.
// Returns the byte length, or -1 when the path cannot be read.
int32_t bloodroot_admin_exe(uint8_t* out, size_t cap) {
    wchar_t path[32768];
    DWORD n = GetModuleFileNameW(NULL, path, 32768u);
    if (n == 0u || n >= 32768u || cap == 0u) return -1;
    int len = WideCharToMultiByte(CP_UTF8, 0, path, (int)n, (char*)out, (int)cap, NULL, NULL);
    return len > 0 ? len : -1;
}
