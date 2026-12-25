// native/win_list.c - bulk directory listing for Bloodroot on Windows.
//
// std.sys.Fs.list on Windows returns only names and kinds: it reads the
// kernel's FILE_ID_BOTH_DIR_INFO batches but drops each entry's EndOfFile,
// FileId and reparse tag. Bloodroot needs sizes, so the old scanner called
// std.sys.Fs.stat for every file, which opens, queries and closes a handle per
// entry. This helper keeps the metadata from the same batch the names arrive
// in: one open per directory and no per-file syscalls.

#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef IO_REPARSE_TAG_APPEXECLINK
#define IO_REPARSE_TAG_APPEXECLINK 0x8000001BL
#endif

#define BROOT_LIST_HEADER 32u
#define BROOT_LIST_BATCH (64u * 1024u)

typedef struct {
    uint32_t name_len;
    uint8_t kind;       // 0 = directory, 1 = file
    uint8_t pad[3];
    uint64_t size;      // logical size in bytes (files only)
    uint64_t file_id;   // volume file id, 0 when the volume has none
    uint64_t modified;  // last write time as local Unix seconds, 0 when unavailable
} BloodrootListHeader;

_Static_assert(sizeof(BloodrootListHeader) == BROOT_LIST_HEADER, "list header layout");

// Long paths need the \\?\ prefix and backslash separators; shorter paths go
// through unchanged so relative and already-extended spellings keep working.
static wchar_t* bloodroot_wide_path(const uint16_t* path, size_t units) {
    int already = units >= 4u && path[0] == '\\' && path[1] == '\\'
        && (path[2] == '?' || path[2] == '.') && path[3] == '\\';
    int long_path = units >= 248u && !already;
    int unc = long_path && units >= 2u && path[0] == '\\' && path[1] == '\\';
    size_t prefix = long_path ? (unc ? 8u : 4u) : 0u;
    wchar_t* out = (wchar_t*)malloc((prefix + units + 1u) * sizeof(wchar_t));
    if (!out) return NULL;
    size_t at = 0u;
    if (long_path) {
        out[at++] = L'\\'; out[at++] = L'\\'; out[at++] = L'?'; out[at++] = L'\\';
        if (unc) {
            out[at++] = L'U'; out[at++] = L'N'; out[at++] = L'C'; out[at++] = L'\\';
        }
    }
    size_t start = unc ? 2u : 0u;
    for (size_t i = start; i < units; i++) {
        uint16_t u = path[i];
        if (long_path && u == '/') u = '\\';
        out[at++] = (wchar_t)u;
    }
    out[at] = 0;
    return out;
}

// Lists one directory into out as packed records:
//   header { u32 name_len, u8 kind, u8 pad[3], u64 size, u64 file_id, u64 modified }
//   followed by name_len bytes of UTF-8 name.
// Returns the bytes written (>= 0), -1 when out is too small (retry with a
// larger buffer), or -2 - GetLastError() on failure.
int64_t bloodroot_list_dir(const uint16_t* path, size_t path_len, uint8_t* out, size_t out_cap) {
    if (path == NULL || path_len == 0u || (out == NULL && out_cap != 0u)) {
        return -2 - (int64_t)ERROR_INVALID_PARAMETER;
    }
    wchar_t* wpath = bloodroot_wide_path(path, path_len);
    if (!wpath) return -2 - (int64_t)ERROR_NOT_ENOUGH_MEMORY;
    HANDLE dir = CreateFileW(
        wpath, FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    DWORD open_error = (dir == INVALID_HANDLE_VALUE) ? GetLastError() : 0u;
    free(wpath);
    if (dir == INVALID_HANDLE_VALUE) return -2 - (int64_t)open_error;

    uint8_t* batch = (uint8_t*)malloc(BROOT_LIST_BATCH);
    if (!batch) {
        CloseHandle(dir);
        return -2 - (int64_t)ERROR_NOT_ENOUGH_MEMORY;
    }

    size_t used = 0u;
    int64_t result = 0;
    for (;;) {
        if (!GetFileInformationByHandleEx(dir, FileIdBothDirectoryInfo, batch, BROOT_LIST_BATCH)) {
            DWORD err = GetLastError();
            if (err != ERROR_NO_MORE_FILES) result = -2 - (int64_t)err;
            break;
        }
        const uint8_t* p = batch;
        for (;;) {
            const FILE_ID_BOTH_DIR_INFO* e = (const FILE_ID_BOTH_DIR_INFO*)p;
            const wchar_t* name = e->FileName;
            DWORD name_units = e->FileNameLength / sizeof(wchar_t);
            int dot = (name_units == 1u && name[0] == L'.')
                || (name_units == 2u && name[0] == L'.' && name[1] == L'.');
            if (!dot) {
                DWORD attrs = e->FileAttributes;
                int kind = -1;
                if ((attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0u) {
                    // Only app execution aliases are plain files; symlinks,
                    // junctions and other reparse points are never followed.
                    if ((DWORD)e->EaSize == (DWORD)IO_REPARSE_TAG_APPEXECLINK) kind = 1;
                } else if ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0u) {
                    kind = 0;
                } else {
                    kind = 1;
                }
                if (kind >= 0) {
                    char utf8[1024];
                    int n = WideCharToMultiByte(
                        CP_UTF8, 0, name, (int)name_units, utf8, (int)sizeof(utf8), NULL, NULL);
                    if (n > 0) {
                        if (used + BROOT_LIST_HEADER + (size_t)n > out_cap) {
                            result = -1;
                            goto done;
                        }
                        BloodrootListHeader* hdr = (BloodrootListHeader*)(out + used);
                        hdr->name_len = (uint32_t)n;
                        hdr->kind = (uint8_t)kind;
                        hdr->pad[0] = 0u; hdr->pad[1] = 0u; hdr->pad[2] = 0u;
                        LONGLONG eof = e->EndOfFile.QuadPart;
                        hdr->size = (kind == 1 && eof > 0) ? (uint64_t)eof : 0u;
                        hdr->file_id = (uint64_t)e->FileId.QuadPart;
                        uint64_t modified = 0u;
                        FILETIME utc;
                        utc.dwLowDateTime = e->LastWriteTime.LowPart;
                        utc.dwHighDateTime = e->LastWriteTime.HighPart;
                        FILETIME local;
                        if (FileTimeToLocalFileTime(&utc, &local)) {
                            ULARGE_INTEGER ticks;
                            ticks.LowPart = local.dwLowDateTime;
                            ticks.HighPart = local.dwHighDateTime;
                            const uint64_t epoch = 116444736000000000ULL;
                            if (ticks.QuadPart > epoch) modified = (ticks.QuadPart - epoch) / 10000000ULL;
                        }
                        hdr->modified = modified;
                        memcpy(out + used + BROOT_LIST_HEADER, utf8, (size_t)n);
                        used += BROOT_LIST_HEADER + (size_t)n;
                    }
                }
            }
            if (e->NextEntryOffset == 0u) break;
            p += e->NextEntryOffset;
        }
    }
done:
    CloseHandle(dir);
    free(batch);
    if (result < 0) return result;
    return (int64_t)used;
}
