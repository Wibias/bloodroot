// native/win_console.c - keeps the CLI output visible from a GUI-subsystem exe.
//
// The executable is marked as a Windows GUI program so double-clicking it
// never opens a console window. When the same exe is run with a CLI command
// from an interactive terminal that did not inherit std handles, attach to
// the parent console and point stdout/stderr at it. Redirected or piped
// handles stay untouched.

#include <windows.h>

void bloodroot_attach_console(void) {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out != NULL && out != INVALID_HANDLE_VALUE) return;
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) return;
    HANDLE con = CreateFileW(
        L"CONOUT$", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL, OPEN_EXISTING, 0, NULL);
    if (con == INVALID_HANDLE_VALUE) return;
    SetStdHandle(STD_OUTPUT_HANDLE, con);
    SetStdHandle(STD_ERROR_HANDLE, con);
    HANDLE in = CreateFileW(
        L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL, OPEN_EXISTING, 0, NULL);
    if (in != INVALID_HANDLE_VALUE) SetStdHandle(STD_INPUT_HANDLE, in);
}
