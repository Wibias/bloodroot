// native/win_disk.c - total and free bytes for a drive root on Windows.

#include <windows.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct {
    uint64_t total;
    uint64_t free;
} BloodrootDiskSpace;

int32_t bloodroot_disk_space(const uint16_t* path, size_t path_len, BloodrootDiskSpace* out) {
    if (path == NULL || path_len == 0u || path_len > 32767u || out == NULL) return 0;
    wchar_t stack_buf[64];
    wchar_t* wpath = stack_buf;
    if (path_len + 1u > 64u) {
        wpath = (wchar_t*)malloc((path_len + 1u) * sizeof(wchar_t));
        if (!wpath) return 0;
    }
    for (size_t i = 0; i < path_len; i++) wpath[i] = (wchar_t)path[i];
    wpath[path_len] = 0;
    ULARGE_INTEGER available, total_bytes, total_free;
    BOOL ok = GetDiskFreeSpaceExW(wpath, &available, &total_bytes, &total_free);
    if (wpath != stack_buf) free(wpath);
    if (!ok) return 0;
    out->total = total_bytes.QuadPart;
    out->free = total_free.QuadPart;
    return 1;
}

uint32_t bloodroot_cluster_size(const uint16_t* path, size_t path_len) {
    if (path == NULL || path_len == 0u || path_len > 32767u) return 0u;
    wchar_t stack_buf[64];
    wchar_t* wpath = stack_buf;
    if (path_len + 1u > 64u) {
        wpath = (wchar_t*)malloc((path_len + 1u) * sizeof(wchar_t));
        if (!wpath) return 0u;
    }
    for (size_t i = 0; i < path_len; i++) wpath[i] = (wchar_t)path[i];
    wpath[path_len] = 0;
    DWORD sectors = 0u, bytes = 0u, free_clusters = 0u, total_clusters = 0u;
    BOOL ok = GetDiskFreeSpaceW(wpath, &sectors, &bytes, &free_clusters, &total_clusters);
    if (wpath != stack_buf) free(wpath);
    if (!ok || bytes == 0u) return 0u;
    return (uint32_t)(sectors * bytes);
}
