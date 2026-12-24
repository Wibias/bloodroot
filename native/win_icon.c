// native/win_icon.c - applies Bloodroot's embedded icon to its window.
//
// The ui package registers its window class without an icon and offers no
// icon call, so the taskbar button and title bar would show the generic
// Windows placeholder. scripts/postbuild.py embeds packaging/AppIcon.ico as
// resource id 1; this helper loads that resource and hands it to the window
// that was created on the calling thread.

#include <windows.h>
#include <stdint.h>
#include <wchar.h>

static BOOL CALLBACK bloodroot_find_window(HWND hwnd, LPARAM param) {
    wchar_t cls[64];
    if (GetClassNameW(hwnd, cls, 64) > 0 && wcscmp(cls, L"BloodUiWindowClass") == 0) {
        *(HWND*)param = hwnd;
        return FALSE;
    }
    return TRUE;
}

// Returns 1 when the window received the icon, 0 when no window or no icon
// resource is present (for example a local build without scripts/postbuild.py).
int32_t bloodroot_set_window_icon(void) {
    HWND hwnd = NULL;
    EnumThreadWindows(GetCurrentThreadId(), bloodroot_find_window, (LPARAM)&hwnd);
    if (hwnd == NULL) return 0;
    HINSTANCE inst = GetModuleHandleW(NULL);
    HICON big = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
    HICON small = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    int32_t applied = 0;
    if (big != NULL) {
        SendMessageW(hwnd, WM_SETICON, (WPARAM)ICON_BIG, (LPARAM)big);
        applied = 1;
    }
    if (small != NULL) {
        SendMessageW(hwnd, WM_SETICON, (WPARAM)ICON_SMALL, (LPARAM)small);
        applied = 1;
    }
    return applied;
}
