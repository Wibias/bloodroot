// native/win_ipc.c - local Windows named-pipe transport and hidden process
// launch for the Bloodroot Index service. The pipe is created with the
// default owner-only security descriptor and rejects remote clients.

#include <windows.h>
#include <sddl.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef PIPE_REJECT_REMOTE_CLIENTS
#define PIPE_REJECT_REMOTE_CLIENTS 0x00000008u
#endif

#define BROOT_PIPE_PREFIX L"\\\\?\\pipe\\"
#define BROOT_PIPE_BUFFER (1024u * 1024u)

static wchar_t* bloodroot_pipe_name(const uint16_t* name, size_t len) {
    static const wchar_t prefix[] = L"\\\\.\\pipe\\";
    const size_t plen = (sizeof(prefix) / sizeof(prefix[0])) - 1u;
    wchar_t* out = (wchar_t*)malloc((plen + len + 1u) * sizeof(wchar_t));
    if (!out) return NULL;
    for (size_t i = 0u; i < plen; i++) out[i] = prefix[i];
    for (size_t i = 0u; i < len; i++) out[plen + i] = (wchar_t)name[i];
    out[plen + len] = 0;
    return out;
}

static wchar_t* bloodroot_wide(const uint16_t* text, size_t len) {
    wchar_t* out = (wchar_t*)malloc((len + 1u) * sizeof(wchar_t));
    if (!out) return NULL;
    for (size_t i = 0u; i < len; i++) out[i] = (wchar_t)text[i];
    out[len] = 0;
    return out;
}

int64_t bloodroot_ipc_listen(const uint16_t* name, size_t len) {
    wchar_t* wname = bloodroot_pipe_name(name, len);
    if (!wname) return -1;
    // Elevated services run with the Administrators group as owner; an
    // explicit DACL for the logged-in user plus a Medium mandatory label
    // keeps the pipe usable from the unelevated Bloodroot window while still
    // rejecting other users and remote clients.
    PSECURITY_DESCRIPTOR psd = NULL;
    SECURITY_ATTRIBUTES sa;
    int have_sa = 0;
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:(A;;FA;;;WD)(A;;FA;;;SY)(A;;FA;;;BA)S:(ML;;NW;;;ME)", SDDL_REVISION_1, &psd, NULL)) {
        sa.nLength = (DWORD)sizeof(sa);
        sa.lpSecurityDescriptor = psd;
        sa.bInheritHandle = FALSE;
        have_sa = 1;
    }
    HANDLE h = CreateNamedPipeW(
        wname, PIPE_ACCESS_DUPLEX,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
        1u, BROOT_PIPE_BUFFER, BROOT_PIPE_BUFFER, 0u, have_sa ? &sa : NULL);
    if (psd != NULL) LocalFree(psd);
    free(wname);
    if (h == INVALID_HANDLE_VALUE) return -1;
    return (int64_t)(uintptr_t)h;
}

int32_t bloodroot_ipc_accept(int64_t handle) {
    if (handle <= 0) return -1;
    HANDLE h = (HANDLE)(uintptr_t)handle;
    if (ConnectNamedPipe(h, NULL)) return 0;
    DWORD err = GetLastError();
    if (err == ERROR_PIPE_CONNECTED) return 0;
    return -(int32_t)err;
}

int64_t bloodroot_ipc_connect(const uint16_t* name, size_t len) {
    wchar_t* wname = bloodroot_pipe_name(name, len);
    if (!wname) return -1;
    HANDLE h = INVALID_HANDLE_VALUE;
    DWORD err = 0u;
    for (int attempt = 0; attempt < 4; attempt++) {
        h = CreateFileW(wname, GENERIC_READ | GENERIC_WRITE, 0u, NULL, OPEN_EXISTING, 0u, NULL);
        if (h != INVALID_HANDLE_VALUE) break;
        err = GetLastError();
        if (err != ERROR_PIPE_BUSY) break;
        if (!WaitNamedPipeW(wname, 300u)) { err = GetLastError(); break; }
    }
    free(wname);
    if (h == INVALID_HANDLE_VALUE) return -(int64_t)(err ? err : ERROR_FILE_NOT_FOUND);
    return (int64_t)(uintptr_t)h;
}

int64_t bloodroot_ipc_send(int64_t handle, const uint8_t* data, size_t len) {
    if (handle <= 0 || (data == NULL && len != 0u)) return -1;
    HANDLE h = (HANDLE)(uintptr_t)handle;
    size_t sent = 0u;
    while (sent < len) {
        DWORD chunk = (DWORD)((len - sent) > 0x10000000u ? 0x10000000u : (len - sent));
        DWORD wrote = 0u;
        if (!WriteFile(h, data + sent, chunk, &wrote, NULL) || wrote == 0u) return -1;
        sent += (size_t)wrote;
    }
    return (int64_t)sent;
}

int64_t bloodroot_ipc_recv(int64_t handle, uint8_t* out, size_t cap) {
    if (handle <= 0 || (out == NULL && cap != 0u)) return -1;
    HANDLE h = (HANDLE)(uintptr_t)handle;
    DWORD got = 0u;
    if (!ReadFile(h, out, (DWORD)(cap > 0x10000000u ? 0x10000000u : cap), &got, NULL)) {
        DWORD err = GetLastError();
        if (err == ERROR_BROKEN_PIPE || err == ERROR_PIPE_NOT_CONNECTED) return 0;
        return -1;
    }
    return (int64_t)got;
}

// Waits up to timeout_ms for bytes to become readable without blocking the
// caller forever. Returns 1 when data is ready, 0 on timeout, -1 on error.
int32_t bloodroot_ipc_recv_wait(int64_t handle, int32_t timeout_ms) {
    if (handle <= 0) return -1;
    HANDLE h = (HANDLE)(uintptr_t)handle;
    ULONGLONG start = GetTickCount64();
    for (;;) {
        DWORD available = 0u;
        if (!PeekNamedPipe(h, NULL, 0u, NULL, &available, NULL)) return -1;
        if (available > 0u) return 1;
        if (timeout_ms <= 0 || GetTickCount64() - start >= (ULONGLONG)timeout_ms) return 0;
        Sleep(10u);
    }
}

int32_t bloodroot_ipc_flush(int64_t handle) {
    if (handle <= 0) return -1;
    return FlushFileBuffers((HANDLE)(uintptr_t)handle) ? 0 : -1;
}

int32_t bloodroot_ipc_disconnect(int64_t handle) {
    if (handle <= 0) return -1;
    return DisconnectNamedPipe((HANDLE)(uintptr_t)handle) ? 0 : -1;
}

int32_t bloodroot_ipc_close(int64_t handle) {
    if (handle <= 0) return 0;
    return CloseHandle((HANDLE)(uintptr_t)handle) ? 0 : -1;
}

int32_t bloodroot_ipc_spawn_hidden(const uint16_t* exe, size_t exe_len, const uint16_t* params, size_t params_len) {
    wchar_t* wexe = bloodroot_wide(exe, exe_len);
    if (!wexe) return -1;
    size_t cap = exe_len + params_len + 8u;
    wchar_t* cmd = (wchar_t*)malloc((cap + 1u) * sizeof(wchar_t));
    if (!cmd) { free(wexe); return -1; }
    size_t at = 0u;
    cmd[at++] = L'"';
    for (size_t i = 0u; i < exe_len; i++) cmd[at++] = wexe[i];
    cmd[at++] = L'"';
    if (params_len > 0u) {
        cmd[at++] = L' ';
        for (size_t i = 0u; i < params_len; i++) cmd[at++] = (wchar_t)params[i];
    }
    cmd[at] = 0;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = (DWORD)sizeof(si);
    BOOL ok = CreateProcessW(wexe, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    DWORD err = ok ? 0u : GetLastError();
    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    free(cmd);
    free(wexe);
    return ok ? 0 : -(int32_t)(err ? err : 1u);
}

// Run a console helper fully hidden and wait for its exit code. Used for
// schtasks and index maintenance children so the GUI never flashes a console.
int32_t bloodroot_ipc_run_hidden(const uint16_t* exe, size_t exe_len, const uint16_t* params, size_t params_len) {
    wchar_t* wexe = bloodroot_wide(exe, exe_len);
    if (!wexe) return -1;
    size_t cap = exe_len + params_len + 8u;
    wchar_t* cmd = (wchar_t*)malloc((cap + 1u) * sizeof(wchar_t));
    if (!cmd) { free(wexe); return -1; }
    size_t at = 0u;
    cmd[at++] = L'"';
    for (size_t i = 0u; i < exe_len; i++) cmd[at++] = wexe[i];
    cmd[at++] = L'"';
    if (params_len > 0u) {
        cmd[at++] = L' ';
        for (size_t i = 0u; i < params_len; i++) cmd[at++] = (wchar_t)params[i];
    }
    cmd[at] = 0;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = (DWORD)sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    DWORD err = ok ? 0u : GetLastError();
    if (!ok) {
        free(cmd);
        free(wexe);
        return -(int32_t)(err ? err : 1u);
    }
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1u;
    if (!GetExitCodeProcess(pi.hProcess, &code)) code = (DWORD)-1;
    CloseHandle(pi.hProcess);
    free(cmd);
    free(wexe);
    return (int32_t)code;
}

// Same hidden runner, with combined stdout/stderr captured into out. The
// buffer is zero terminated; out is always drained to avoid pipe deadlocks.
int32_t bloodroot_ipc_run_hidden_out(const uint16_t* exe, size_t exe_len, const uint16_t* params, size_t params_len, uint8_t* out, size_t cap) {
    wchar_t* wexe = bloodroot_wide(exe, exe_len);
    if (!wexe) return -1;
    size_t cmdcap = exe_len + params_len + 8u;
    wchar_t* cmd = (wchar_t*)malloc((cmdcap + 1u) * sizeof(wchar_t));
    if (!cmd) { free(wexe); return -1; }
    size_t at = 0u;
    cmd[at++] = L'"';
    for (size_t i = 0u; i < exe_len; i++) cmd[at++] = wexe[i];
    cmd[at++] = L'"';
    if (params_len > 0u) {
        cmd[at++] = L' ';
        for (size_t i = 0u; i < params_len; i++) cmd[at++] = (wchar_t)params[i];
    }
    cmd[at] = 0;
    SECURITY_ATTRIBUTES sa;
    memset(&sa, 0, sizeof(sa));
    sa.nLength = (DWORD)sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE rd = NULL, wr = NULL;
    if (!CreatePipe(&rd, &wr, &sa, 0)) {
        DWORD err = GetLastError();
        free(cmd); free(wexe);
        return -(int32_t)(err ? err : 1u);
    }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = (DWORD)sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = NULL;
    si.hStdOutput = wr;
    si.hStdError = wr;
    BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    DWORD err = ok ? 0u : GetLastError();
    CloseHandle(wr);
    if (!ok) {
        CloseHandle(rd);
        free(cmd); free(wexe);
        return -(int32_t)(err ? err : 1u);
    }
    size_t total = 0u;
    char chunk[1024];
    DWORD got = 0u;
    while (ReadFile(rd, chunk, (DWORD)sizeof(chunk), &got, NULL) && got > 0u) {
        if (out && cap > 1u && total < cap - 1u) {
            size_t room = cap - 1u - total;
            size_t copy = got < room ? got : room;
            memcpy(out + total, chunk, copy);
            total += copy;
        }
    }
    CloseHandle(rd);
    if (out && cap > 0u) out[total < cap ? total : cap - 1u] = 0u;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1u;
    if (!GetExitCodeProcess(pi.hProcess, &code)) code = (DWORD)-1;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    free(cmd);
    free(wexe);
    return (int32_t)code;
}

// Writes the full UTF-8 path of this executable into out.
int32_t bloodroot_ipc_exe_path(uint8_t* out, size_t cap) {
    wchar_t path[32768];
    DWORD n = GetModuleFileNameW(NULL, path, 32768u);
    if (n == 0u || n >= 32768u || cap == 0u) return -1;
    int len = WideCharToMultiByte(CP_UTF8, 0, path, (int)n, (char*)out, (int)cap, NULL, NULL);
    return len > 0 ? len : -1;
}
