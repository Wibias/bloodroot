// native/win_service.c - real Windows service host + SCM controls for Index.
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include <stdint.h>
#include <stdlib.h>

static SERVICE_STATUS_HANDLE g_ssh = NULL;
static SERVICE_STATUS g_status;
static PROCESS_INFORMATION g_child;
static int g_child_started = 0;
static CRITICAL_SECTION g_lock;

static void set_state(DWORD state, DWORD exit_code) {
    g_status.dwCurrentState = state;
    g_status.dwWin32ExitCode = exit_code;
    g_status.dwControlsAccepted = state == SERVICE_RUNNING ? SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN : 0u;
    if (g_ssh) SetServiceStatus(g_ssh, &g_status);
}

static void stop_child(void) {
    EnterCriticalSection(&g_lock);
    if (g_child_started) {
        TerminateProcess(g_child.hProcess, 0u);
        WaitForSingleObject(g_child.hProcess, 5000u);
        CloseHandle(g_child.hProcess);
        CloseHandle(g_child.hThread);
        g_child_started = 0;
    }
    LeaveCriticalSection(&g_lock);
}

static void WINAPI service_ctrl(DWORD ctrl) {
    if (ctrl == SERVICE_CONTROL_STOP || ctrl == SERVICE_CONTROL_SHUTDOWN) {
        set_state(SERVICE_STOP_PENDING, 0u);
        stop_child();
        set_state(SERVICE_STOPPED, 0u);
    }
}

static void WINAPI service_main(DWORD argc, LPWSTR* argv) {
    (void)argc; (void)argv;
    InitializeCriticalSection(&g_lock);
    memset(&g_status, 0, sizeof(g_status));
    g_status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_ssh = RegisterServiceCtrlHandlerW(L"BloodrootIndex", service_ctrl);
    if (!g_ssh) return;
    set_state(SERVICE_START_PENDING, 0u);
    wchar_t exe[32768];
    DWORD n = GetModuleFileNameW(NULL, exe, 32768u);
    if (n == 0u || n >= 32768u) { set_state(SERVICE_STOPPED, ERROR_FILE_NOT_FOUND); return; }
    wchar_t cmd[33500];
    _snwprintf(cmd, 33499u, L"\"%ls\" index serve --all --elevated --quiet --interval 2000", exe);
    cmd[33499] = 0;
    STARTUPINFOW si;
    memset(&si, 0, sizeof(si));
    si.cb = (DWORD)sizeof(si);
    memset(&g_child, 0, sizeof(g_child));
    if (!CreateProcessW(exe, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &g_child)) {
        set_state(SERVICE_STOPPED, GetLastError());
        return;
    }
    g_child_started = 1;
    set_state(SERVICE_RUNNING, 0u);
    WaitForSingleObject(g_child.hProcess, INFINITE);
    stop_child();
    set_state(SERVICE_STOPPED, 0u);
}

int32_t bloodroot_service_host(void) {
    SERVICE_TABLE_ENTRYW table[] = {
        { (LPWSTR)L"BloodrootIndex", service_main },
        { NULL, NULL }
    };
    return StartServiceCtrlDispatcherW(table) ? 0 : (int32_t)GetLastError();
}

static int32_t scm_error(void) { return -(int32_t)GetLastError(); }

int32_t bloodroot_service_install(void) {
    wchar_t exe[32768];
    DWORD n = GetModuleFileNameW(NULL, exe, 32768u);
    if (n == 0u || n >= 32768u) return -(int32_t)GetLastError();
    wchar_t cmd[33500];
    _snwprintf(cmd, 33499u, L"\"%ls\" --service-host", exe);
    cmd[33499] = 0;
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CREATE_SERVICE);
    if (!scm) return scm_error();
    SC_HANDLE svc = CreateServiceW(scm, L"BloodrootIndex", L"Bloodroot Index", SERVICE_ALL_ACCESS,
        SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL, cmd, NULL, NULL, NULL, NULL, NULL);
    int32_t result = 0;
    if (!svc) {
        DWORD err = GetLastError();
        if (err == ERROR_SERVICE_EXISTS) {
            svc = OpenServiceW(scm, L"BloodrootIndex", SERVICE_ALL_ACCESS);
            if (svc) {
                if (!ChangeServiceConfigW(svc, SERVICE_NO_CHANGE, SERVICE_AUTO_START, SERVICE_NO_CHANGE,
                        cmd, NULL, NULL, NULL, NULL, NULL, NULL)) result = scm_error();
            } else result = scm_error();
        } else result = -(int32_t)err;
    }
    if (svc) {
        if (result == 0 && !StartServiceW(svc, 0u, NULL)) {
            DWORD err = GetLastError();
            if (err != ERROR_SERVICE_ALREADY_RUNNING) result = -(int32_t)err;
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return result;
}

int32_t bloodroot_service_uninstall(void) {
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) return scm_error();
    SC_HANDLE svc = OpenServiceW(scm, L"BloodrootIndex", SERVICE_STOP | DELETE | SERVICE_QUERY_STATUS);
    if (!svc) {
        int32_t r = scm_error();
        CloseServiceHandle(scm);
        return r;
    }
    SERVICE_STATUS st;
    if (ControlService(svc, SERVICE_CONTROL_STOP, &st)) {
        for (int i = 0; i < 60; i++) {
            if (!QueryServiceStatus(svc, &st) || st.dwCurrentState == SERVICE_STOPPED) break;
            Sleep(100u);
        }
    }
    int32_t result = DeleteService(svc) ? 0 : scm_error();
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return result;
}

int32_t bloodroot_service_start(void) {
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) return scm_error();
    SC_HANDLE svc = OpenServiceW(scm, L"BloodrootIndex", SERVICE_START | SERVICE_QUERY_STATUS);
    if (!svc) { int32_t r = scm_error(); CloseServiceHandle(scm); return r; }
    int32_t result = StartServiceW(svc, 0u, NULL) ? 0 : scm_error();
    if (result == -ERROR_SERVICE_ALREADY_RUNNING) result = 0;
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return result;
}

int32_t bloodroot_service_stop(void) {
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) return scm_error();
    SC_HANDLE svc = OpenServiceW(scm, L"BloodrootIndex", SERVICE_STOP | SERVICE_QUERY_STATUS);
    if (!svc) { int32_t r = scm_error(); CloseServiceHandle(scm); return r; }
    SERVICE_STATUS st;
    int32_t result = 0;
    if (!ControlService(svc, SERVICE_CONTROL_STOP, &st)) {
        int32_t r = scm_error();
        if (r != -ERROR_SERVICE_NOT_ACTIVE) result = r;
    }
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return result;
}

int32_t bloodroot_service_state(void) {
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) return scm_error();
    SC_HANDLE svc = OpenServiceW(scm, L"BloodrootIndex", SERVICE_QUERY_STATUS);
    if (!svc) { int32_t r = scm_error(); CloseServiceHandle(scm); return r; }
    SERVICE_STATUS st;
    int32_t state = QueryServiceStatus(svc, &st) ? (int32_t)st.dwCurrentState : scm_error();
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return state;
}

