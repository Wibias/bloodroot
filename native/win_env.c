// win_env.c - process-local renderer defaults for the Windows GUI.
//
// The D3D12 hardware path of ui keeps large GPU driver allocations alive
// (about 70-80 MB on the development machine, plus a busy driver thread).
// Bloodroot is a light 2D utility, so it defaults to ui's CPU rasterizer
// (WARP) and lets users opt back into hardware D3D12 explicitly.

#include <windows.h>
#include <stdint.h>

void bloodroot_renderer_defaults(void) {
    wchar_t value[16];
    SetLastError(0u);
    DWORD n = GetEnvironmentVariableW(L"BLOOD_UI_FORCE_WARP", value, 16u);
    if (n != 0u || GetLastError() != ERROR_ENVVAR_NOT_FOUND) return;

    SetLastError(0u);
    DWORD g = GetEnvironmentVariableW(L"BLOODROOT_USE_GPU", value, 16u);
    int use_gpu = g > 0u && value[0] == L'1';
    if (!use_gpu) SetEnvironmentVariableW(L"BLOOD_UI_FORCE_WARP", L"1");
}
