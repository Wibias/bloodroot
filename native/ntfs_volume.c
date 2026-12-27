// ntfs_volume.c - opens an NTFS volume read-only and reads $MFT's data runs.
//
// Part of the Bloodroot Index extension (native helpers behind Blood FFI).
// The volume handle is opened with GENERIC_READ only; nothing here writes.

#include "ntfs.h"
#include <stdlib.h>
#include <string.h>

int ntfs_volume_paths(const uint16_t* root, size_t root_len, wchar_t* volume_path, wchar_t* root_path) {
    if (root == NULL || root_len == 0u || root_len > 8u) return 0;
    wchar_t letter = 0;
    for (size_t i = 0; i < root_len; i++) {
        uint16_t u = root[i];
        if (u >= 'A' && u <= 'Z') { letter = (wchar_t)u; break; }
        if (u >= 'a' && u <= 'z') { letter = (wchar_t)(u - 'a' + 'A'); break; }
        if (u != ' ' && u != '/' && u != '\\') return 0;
    }
    if (letter == 0) return 0;
    volume_path[0] = L'\\'; volume_path[1] = L'\\'; volume_path[2] = L'.'; volume_path[3] = L'\\';
    volume_path[4] = letter; volume_path[5] = L':'; volume_path[6] = 0;
    root_path[0] = letter; root_path[1] = L':'; root_path[2] = L'\\'; root_path[3] = 0;
    return 1;
}

int32_t bloodroot_ntfs_volume(const uint16_t* root, size_t root_len, BloodrootNtfsInfo* out) {
    if (out == NULL) return ERROR_INVALID_PARAMETER;
    memset(out, 0, sizeof(*out));
    wchar_t vol[8], rootp[4];
    if (!ntfs_volume_paths(root, root_len, vol, rootp)) return ERROR_INVALID_PARAMETER;
    wchar_t fs[32];
    if (!GetVolumeInformationW(rootp, NULL, 0, NULL, NULL, NULL, fs, 32)) return (int32_t)GetLastError();
    if (_wcsicmp(fs, L"NTFS") != 0) return -1;
    out->is_ntfs = 1u;
    HANDLE h = CreateFileW(vol, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (h == INVALID_HANDLE_VALUE) return (int32_t)GetLastError();
    NTFS_VOLUME_DATA_BUFFER vd;
    DWORD got = 0;
    if (!DeviceIoControl(h, FSCTL_GET_NTFS_VOLUME_DATA, NULL, 0, &vd, sizeof(vd), &got, NULL)) {
        int32_t err = (int32_t)GetLastError();
        CloseHandle(h);
        return err;
    }
    CloseHandle(h);
    out->bytes_per_sector = vd.BytesPerSector;
    out->bytes_per_cluster = vd.BytesPerCluster;
    out->bytes_per_record = vd.BytesPerFileRecordSegment;
    out->total_clusters = vd.TotalClusters.QuadPart;
    out->free_clusters = vd.FreeClusters.QuadPart;
    out->mft_valid_length = vd.MftValidDataLength.QuadPart;
    out->mft_start_lcn = vd.MftStartLcn.QuadPart;
    out->volume_serial = (uint64_t)vd.VolumeSerialNumber.QuadPart;
    return 0;
}

uint64_t bloodroot_ntfs_open(const uint16_t* root, size_t root_len, int32_t* err) {
    if (err) *err = 0;
    wchar_t vol[8], rootp[4];
    if (!ntfs_volume_paths(root, root_len, vol, rootp)) { if (err) *err = ERROR_INVALID_PARAMETER; return 0u; }
    wchar_t fs[32];
    if (!GetVolumeInformationW(rootp, NULL, 0, NULL, NULL, NULL, fs, 32)) { if (err) *err = (int32_t)GetLastError(); return 0u; }
    if (_wcsicmp(fs, L"NTFS") != 0) { if (err) *err = -1; return 0u; }
    HANDLE h = CreateFileW(vol, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (h == INVALID_HANDLE_VALUE) { if (err) *err = (int32_t)GetLastError(); return 0u; }
    NTFS_VOLUME_DATA_BUFFER vd;
    DWORD got = 0;
    if (!DeviceIoControl(h, FSCTL_GET_NTFS_VOLUME_DATA, NULL, 0, &vd, sizeof(vd), &got, NULL)) {
        if (err) *err = (int32_t)GetLastError();
        CloseHandle(h);
        return 0u;
    }
    uint32_t cluster = vd.BytesPerCluster;
    uint32_t record = vd.BytesPerFileRecordSegment;
    if (cluster == 0u || record < 512u || record > 65536u || cluster < record || (cluster % record) != 0u) {
        if (err) *err = ERROR_NOT_SUPPORTED;
        CloseHandle(h);
        return 0u;
    }
    size_t out_cap = 16u + (size_t)record + 1024u;
    uint8_t* out_buf = (uint8_t*)malloc(out_cap);
    if (!out_buf) { if (err) *err = ERROR_NOT_ENOUGH_MEMORY; CloseHandle(h); return 0u; }
    NTFS_FILE_RECORD_INPUT_BUFFER in;
    in.FileReferenceNumber.QuadPart = 0;
    if (!DeviceIoControl(h, FSCTL_GET_NTFS_FILE_RECORD, &in, sizeof(in), out_buf, (DWORD)out_cap, &got, NULL)) {
        if (err) *err = (int32_t)GetLastError();
        free(out_buf);
        CloseHandle(h);
        return 0u;
    }
    NTFS_FILE_RECORD_OUTPUT_BUFFER* rec_out = (NTFS_FILE_RECORD_OUTPUT_BUFFER*)out_buf;
    size_t rec_off = offsetof(NTFS_FILE_RECORD_OUTPUT_BUFFER, FileRecordBuffer);
    size_t rec_len = rec_out->FileRecordLength;
    if (got < rec_off || rec_len < 48u || rec_off + rec_len > got || rec_len > record + 64u) {
        if (err) *err = ERROR_FILE_CORRUPT;
        free(out_buf);
        CloseHandle(h);
        return 0u;
    }
    uint8_t* rec_copy = (uint8_t*)malloc(rec_len);
    if (!rec_copy) { if (err) *err = ERROR_NOT_ENOUGH_MEMORY; free(out_buf); CloseHandle(h); return 0u; }
    memcpy(rec_copy, out_buf + rec_off, rec_len);
    free(out_buf);
    if (!ntfs_fixup(rec_copy, rec_len)) { if (err) *err = ERROR_FILE_CORRUPT; free(rec_copy); CloseHandle(h); return 0u; }
    NtfsRun* runs = (NtfsRun*)calloc(BROOT_MAX_RUNS, sizeof(NtfsRun));
    if (!runs) { if (err) *err = ERROR_NOT_ENOUGH_MEMORY; free(rec_copy); CloseHandle(h); return 0u; }
    uint64_t data_size = 0;
    int resident = 0;
    int run_count = ntfs_parse_runs(rec_copy, rec_len, runs, BROOT_MAX_RUNS, &data_size, &resident);
    free(rec_copy);
    if (run_count <= 0 || resident) { if (err) *err = ERROR_FILE_CORRUPT; free(runs); CloseHandle(h); return 0u; }
    if ((uint32_t)run_count > BROOT_MAX_RUNS) { if (err) *err = ERROR_NOT_SUPPORTED; free(runs); CloseHandle(h); return 0u; }
    NtfsHandle* nh = (NtfsHandle*)calloc(1, sizeof(NtfsHandle));
    if (!nh) { if (err) *err = ERROR_NOT_ENOUGH_MEMORY; free(runs); CloseHandle(h); return 0u; }
    size_t chunk_cap = 16u * 1024u * 1024u;
    chunk_cap -= chunk_cap % cluster;
    if (chunk_cap < cluster) chunk_cap = cluster;
    nh->chunk = (uint8_t*)malloc(chunk_cap);
    if (!nh->chunk) { if (err) *err = ERROR_NOT_ENOUGH_MEMORY; free(nh); free(runs); CloseHandle(h); return 0u; }
    nh->volume = h;
    nh->cluster = cluster;
    nh->record_size = record;
    nh->total_records = vd.MftValidDataLength.QuadPart / record;
    nh->runs = runs;
    nh->run_count = (uint32_t)run_count;
    nh->chunk_cap = chunk_cap;
    nh->next_record = 0;
    nh->chunk_valid = 0;
    return (uint64_t)(uintptr_t)nh;
}

void bloodroot_ntfs_close(uint64_t handle) {
    NtfsHandle* nh = (NtfsHandle*)(uintptr_t)handle;
    if (!nh) return;
    if (nh->volume != INVALID_HANDLE_VALUE) CloseHandle(nh->volume);
    free(nh->runs);
    free(nh->chunk);
    free(nh);
}

void bloodroot_ntfs_rewind(uint64_t handle) {
    NtfsHandle* nh = (NtfsHandle*)(uintptr_t)handle;
    if (!nh) return;
    nh->next_record = 0u;
    nh->chunk_valid = 0;
    nh->chunk_start = 0u;
    nh->chunk_len = 0u;
    nh->last_error = 0;
}

int32_t bloodroot_ntfs_info(uint64_t handle, BloodrootNtfsInfo* out) {
    NtfsHandle* nh = (NtfsHandle*)(uintptr_t)handle;
    if (!nh || out == NULL) return ERROR_INVALID_PARAMETER;
    memset(out, 0, sizeof(*out));
    out->bytes_per_cluster = nh->cluster;
    out->bytes_per_record = nh->record_size;
    out->is_ntfs = 1u;
    out->mft_valid_length = nh->total_records * nh->record_size;
    return 0;
}

// Reads the next chunk window (16 MiB by default) of the $MFT stream starting
// at the cluster that contains stream_offset. The window never crosses a data
// run; larger reads plus FILE_FLAG_SEQUENTIAL_SCAN keep sequential MFT I/O hot.
int ntfs_load_chunk(NtfsHandle* nh, uint64_t stream_offset) {
    uint64_t vcn = stream_offset / nh->cluster;
    nh->chunk_valid = 0;
    for (uint32_t i = 0; i < nh->run_count; i++) {
        NtfsRun* r = &nh->runs[i];
        if (vcn >= r->vcn && vcn < r->vcn + r->clusters) {
            uint64_t in_run = vcn - r->vcn;
            uint64_t avail = r->clusters - in_run;
            uint64_t want_clusters = nh->chunk_cap / nh->cluster;
            if (want_clusters > avail) want_clusters = avail;
            size_t want = (size_t)(want_clusters * nh->cluster);
            uint64_t file_off = (r->lcn + in_run) * (uint64_t)nh->cluster;
            OVERLAPPED ov;
            memset(&ov, 0, sizeof(ov));
            ov.Offset = (DWORD)(file_off & 0xFFFFFFFFu);
            ov.OffsetHigh = (DWORD)(file_off >> 32);
            DWORD got = 0;
            if (!ReadFile(nh->volume, nh->chunk, (DWORD)want, &got, &ov)) {
                nh->last_error = (int32_t)GetLastError();
                return 0;
            }
            nh->chunk_start = vcn * nh->cluster;
            nh->chunk_len = got;
            nh->chunk_valid = got > 0u;
            return nh->chunk_valid;
        }
    }
    return 0;
}

