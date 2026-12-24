// native/ntfs.c - read-only NTFS MFT and USN access for the Bloodroot Index extension.
//
// Everything and WizTree both get their speed from reading the NTFS Master
// File Table and USN journal directly instead of walking directories. This
// helper exposes the same kernel data to Blood through small, bounds-checked
// batches:
//   - bloodroot_ntfs_open        opens a volume read-only and reads $MFT's runs
//   - bloodroot_ntfs_mft_next    streams in-use MFT records (name, parent, size)
//   - bloodroot_ntfs_record      refreshes one record by file reference
//   - bloodroot_ntfs_usn_state / bloodroot_ntfs_usn_changes  incremental changes
//   - bloodroot_ntfs_parse_record pure record parser (also used by tests)
//
// Nothing here writes to the volume. Every structure offset is validated
// against its record/buffer length before use; on malformed input the call
// fails with an error code and Blood falls back to the directory scanner.

#include <windows.h>
#include <winioctl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define BROOT_MFT_HEADER 40u
#define BROOT_USN_HEADER 32u
#define BROOT_MAX_RUNS 4096u
#define BROOT_MAX_NAME 1024u

typedef struct {
    uint32_t record;
    uint8_t kind;       // 0 = file, 1 = directory
    uint8_t pad[3];
    uint64_t file_ref;
    uint64_t parent_ref;
    uint64_t size;
    uint32_t attrs;
    uint16_t name_len;
    uint16_t pad2;
} BloodrootMftEntry;

typedef struct {
    uint64_t file_ref;
    uint64_t parent_ref;
    uint32_t reason;
    uint32_t attrs;
    uint16_t name_len;
    uint16_t pad;
    uint32_t pad2;
} BloodrootUsnEntry;

_Static_assert(sizeof(BloodrootMftEntry) == BROOT_MFT_HEADER, "MFT entry layout");
_Static_assert(sizeof(BloodrootUsnEntry) == BROOT_USN_HEADER, "USN entry layout");

typedef struct {
    uint32_t bytes_per_sector;
    uint32_t bytes_per_cluster;
    uint32_t bytes_per_record;
    uint32_t is_ntfs;
    uint64_t total_clusters;
    uint64_t free_clusters;
    uint64_t mft_valid_length;
    uint64_t mft_start_lcn;
    uint64_t volume_serial;
} BloodrootNtfsInfo;

typedef struct {
    uint64_t journal_id;
    uint64_t next_usn;
} BloodrootUsnState;

typedef struct {
    uint64_t vcn;
    uint64_t lcn;
    uint64_t clusters;
} NtfsRun;

typedef struct {
    HANDLE volume;
    int32_t last_error;
    uint32_t cluster;
    uint32_t record_size;
    uint64_t total_records;
    uint64_t next_record;
    NtfsRun* runs;
    uint32_t run_count;
    uint8_t* chunk;
    size_t chunk_cap;
    uint64_t chunk_start;
    size_t chunk_len;
    int chunk_valid;
} NtfsHandle;

static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t rd64(const uint8_t* p) {
    return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32);
}
static int64_t rdi(const uint8_t* p, unsigned bytes) {
    uint64_t v = 0;
    for (unsigned i = 0; i < bytes; i++) v |= (uint64_t)p[i] << (8u * i);
    if (bytes < 8u && (p[bytes - 1u] & 0x80u)) v |= ~((1ULL << (8u * bytes)) - 1ULL);
    return (int64_t)v;
}

// Applies the NTFS update sequence array to a copy of the record so the
// trailing two bytes of every sector hold the real data. Idempotent: applying
// it to an already-fixed record writes the same values.
static int ntfs_fixup(uint8_t* rec, size_t len) {
    if (len < 48u) return 0;
    uint16_t usa_off = rd16(rec + 4);
    uint16_t usa_cnt = rd16(rec + 6);
    if (usa_cnt == 0u || usa_cnt > 1024u) return 0;
    size_t stride = 512u;
    if (len >= 1024u && (size_t)usa_cnt == len / 512u + 1u) stride = 512u;
    else if (usa_cnt > 1u && len % (usa_cnt - 1u) == 0u) stride = len / (usa_cnt - 1u);
    else return 0;
    if (stride < 2u || (size_t)usa_off + (size_t)usa_cnt * 2u > len) return 0;
    if ((size_t)(usa_cnt - 1u) * stride > len) return 0;
    for (uint16_t i = 1; i < usa_cnt; i++) {
        size_t pos = (size_t)i * stride - 2u;
        rec[pos] = rec[usa_off + (size_t)i * 2u];
        rec[pos + 1u] = rec[usa_off + (size_t)i * 2u + 1u];
    }
    return 1;
}

// Decodes the unnamed $DATA attribute of a (fixup-applied) record into runs.
// Returns the number of runs, or -1 on malformed input. data_size receives the
// attribute's real size (or the resident value length).
static int ntfs_parse_runs(const uint8_t* rec, size_t len, NtfsRun* runs, uint32_t max_runs, uint64_t* data_size, int* resident) {
    if (len < 48u || memcmp(rec, "FILE", 4) != 0) return -1;
    uint16_t first = rd16(rec + 0x14);
    uint32_t used = rd32(rec + 0x18);
    if (used < 48u || used > len) used = (uint32_t)len;
    size_t off = first;
    if (off >= used) return -1;
    int count = 0;
    while (off + 4u <= used) {
        uint32_t type = rd32(rec + off);
        if (type == 0xFFFFFFFFu) break;
        uint32_t alen = rd32(rec + off + 4u);
        if (alen < 16u || off + alen > used) break;
        if (type == 0x80u && rec[off + 9u] == 0u) {
            if (rec[off + 8u] == 0u) {
                if (alen >= 24u) {
                    uint32_t vlen = rd32(rec + off + 16u);
                    if (data_size) *data_size = vlen;
                    if (resident) *resident = 1;
                    return 0;
                }
            } else if (alen >= 64u) {
                uint64_t start_vcn = rd64(rec + off + 16u);
                uint16_t run_off = rd16(rec + off + 32u);
                if (data_size) *data_size = rd64(rec + off + 48u);
                if (resident) *resident = 0;
                size_t pos = off + run_off;
                if (run_off < 64u || pos > off + alen) return -1;
                uint64_t vcn = start_vcn;
                int64_t lcn = 0;
                while (pos < off + alen) {
                    uint8_t hdr = rec[pos++];
                    if (hdr == 0u) break;
                    unsigned lsz = hdr & 0x0Fu;
                    unsigned osz = (hdr >> 4u) & 0x0Fu;
                    if (lsz == 0u || lsz > 8u || osz > 8u || pos + lsz + osz > off + alen) return -1;
                    uint64_t length = 0;
                    for (unsigned i = 0; i < lsz; i++) length |= (uint64_t)rec[pos + i] << (8u * i);
                    pos += lsz;
                    if (length == 0u) return -1;
                    if (osz == 0u) { vcn += length; continue; }
                    int64_t delta = rdi(rec + pos, osz);
                    pos += osz;
                    lcn += delta;
                    if (lcn < 0) return -1;
                    if ((uint32_t)count < max_runs && runs) {
                        runs[count].vcn = vcn;
                        runs[count].lcn = (uint64_t)lcn;
                        runs[count].clusters = length;
                    }
                    count++;
                    vcn += length;
                }
                return count;
            }
        }
        off += alen;
    }
    return -1;
}

static int ntfs_utf16_to_utf8(const uint8_t* src, size_t units, char* out, size_t out_cap) {
    if (units == 0u || units > 255u) return 0;
    wchar_t wbuf[256];
    for (size_t i = 0; i < units; i++) wbuf[i] = (wchar_t)rd16(src + i * 2u);
    int n = WideCharToMultiByte(CP_UTF8, 0, wbuf, (int)units, out, (int)out_cap, NULL, NULL);
    return n > 0 ? n : 0;
}

// Parses one MFT record. Writes one packed BloodrootMftEntry plus UTF-8 name
// per non-DOS $FILE_NAME attribute (the first is the primary name, byte 5 of
// the header is 1 for additional hard-link names). Returns bytes written
// (0 when the record is unused, an extension record, or has no name), or -1
// when out is too small.
int64_t bloodroot_ntfs_parse_record(const uint8_t* raw, size_t raw_len, uint32_t record_no, uint8_t* out, size_t out_cap) {
    if (raw == NULL || raw_len < 48u || memcmp(raw, "FILE", 4) != 0) return 0;
    uint8_t* rec = (uint8_t*)malloc(raw_len);
    if (!rec) return 0;
    memcpy(rec, raw, raw_len);
    if (!ntfs_fixup(rec, raw_len)) { free(rec); return 0; }
    uint16_t flags = rd16(rec + 0x16);
    if ((flags & 1u) == 0u || rd64(rec + 0x20) != 0u) { free(rec); return 0; }
    uint16_t first = rd16(rec + 0x14);
    uint32_t used = rd32(rec + 0x18);
    if (used < 48u || used > raw_len) used = (uint32_t)raw_len;
    uint64_t data_size = 0;
    int data_found = 0;
    size_t scan = first;
    while (scan + 4u <= used) {
        uint32_t type = rd32(rec + scan);
        if (type == 0xFFFFFFFFu) break;
        uint32_t alen = rd32(rec + scan + 4u);
        if (alen < 16u || scan + alen > used) break;
        if (type == 0x80u && rec[scan + 9u] == 0u && !data_found) {
            if (rec[scan + 8u] == 0u) {
                if (alen >= 24u) { data_size = rd32(rec + scan + 16u); data_found = 1; }
            } else if (alen >= 64u) {
                data_size = rd64(rec + scan + 48u); data_found = 1;
            }
        }
        scan += alen;
    }
    const uint8_t* names[64];
    uint16_t units[64];
    uint8_t ns[64];
    uint64_t parents[64];
    uint64_t fnsizes[64];
    uint32_t fattrs[64];
    int nnames = 0;
    size_t off = first;
    while (off + 4u <= used) {
        uint32_t type = rd32(rec + off);
        if (type == 0xFFFFFFFFu) break;
        uint32_t alen = rd32(rec + off + 4u);
        if (alen < 16u || off + alen > used) break;
        if (type == 0x30u && rec[off + 8u] == 0u) {
            uint32_t vlen = rd32(rec + off + 16u);
            uint16_t voff = rd16(rec + off + 20u);
            if (voff >= 24u && (size_t)voff + 0x42u <= alen && vlen >= 0x42u && (size_t)voff + vlen <= alen) {
                const uint8_t* v = rec + off + voff;
                uint8_t fn_len = v[0x40];
                uint8_t fn_ns = v[0x41];
                if (fn_len > 0u && fn_len <= 255u && 0x42u + (size_t)fn_len * 2u <= vlen && fn_ns != 2u && nnames < 64) {
                    names[nnames] = v + 0x42;
                    units[nnames] = fn_len;
                    ns[nnames] = fn_ns;
                    parents[nnames] = rd64(v);
                    fnsizes[nnames] = rd64(v + 0x30);
                    fattrs[nnames] = rd32(v + 0x38);
                    nnames++;
                }
            }
        }
        off += alen;
    }
    if (nnames == 0) { free(rec); return 0; }
    for (int i = 1; i < nnames; i++) {
        if (ns[0] == 0u && (ns[i] == 1u || ns[i] == 3u)) {
            const uint8_t* tp = names[0]; names[0] = names[i]; names[i] = tp;
            uint16_t tu = units[0]; units[0] = units[i]; units[i] = tu;
            uint8_t tn = ns[0]; ns[0] = ns[i]; ns[i] = tn;
            uint64_t t64 = parents[0]; parents[0] = parents[i]; parents[i] = t64;
            t64 = fnsizes[0]; fnsizes[0] = fnsizes[i]; fnsizes[i] = t64;
            uint32_t t32 = fattrs[0]; fattrs[0] = fattrs[i]; fattrs[i] = t32;
        }
    }
    for (int i = 0; i < nnames; i++) {
        if (names[i] == NULL) continue;
        for (int j = i + 1; j < nnames; j++) {
            if (names[j] == NULL) continue;
            if (parents[i] == parents[j] && units[i] == units[j]) {
                int same = 1;
                for (uint16_t k = 0; k < units[i]; k++) {
                    if (rd16(names[i] + (size_t)k * 2u) != rd16(names[j] + (size_t)k * 2u)) { same = 0; break; }
                }
                if (same) names[j] = NULL;
            }
        }
    }
    int64_t written = 0;
    int primary = 0;
    for (int i = 0; i < nnames; i++) {
        if (names[i] == NULL) continue;
        char utf8[BROOT_MAX_NAME];
        int n = ntfs_utf16_to_utf8(names[i], units[i], utf8, sizeof(utf8));
        if (n <= 0) continue;
        if (out == NULL || out_cap < (size_t)written + BROOT_MFT_HEADER + (size_t)n) { free(rec); return -1; }
        int is_dir = (fattrs[i] & FILE_ATTRIBUTE_DIRECTORY) != 0u;
        BloodrootMftEntry hdr;
        memset(&hdr, 0, sizeof(hdr));
        hdr.record = record_no;
        hdr.kind = is_dir ? 1u : 0u;
        hdr.pad[0] = primary ? 1u : 0u;
        primary = 1;
        hdr.file_ref = ((uint64_t)record_no & 0x0000FFFFFFFFFFFFULL);
        hdr.parent_ref = parents[i];
        hdr.size = is_dir ? 0u : (data_found ? data_size : fnsizes[i]);
        hdr.attrs = fattrs[i];
        hdr.name_len = (uint16_t)n;
        memcpy(out + written, &hdr, BROOT_MFT_HEADER);
        memcpy(out + written + BROOT_MFT_HEADER, utf8, (size_t)n);
        written += (int64_t)(BROOT_MFT_HEADER + (size_t)n);
    }
    free(rec);
    return written;
}

static int ntfs_volume_paths(const uint16_t* root, size_t root_len, wchar_t* volume_path, wchar_t* root_path) {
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
    HANDLE h = CreateFileW(vol, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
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
    HANDLE h = CreateFileW(vol, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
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
    size_t chunk_cap = 1024u * 1024u;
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

static int ntfs_load_chunk(NtfsHandle* nh, uint64_t stream_offset) {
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

// Streams the next batch of in-use MFT records packed as BloodrootMftEntry
// records. Returns bytes written (0 at end), -1 when out is too small (the
// same records are retried), or -2 with err set on I/O failure.
int64_t bloodroot_ntfs_mft_next(uint64_t handle, uint8_t* out, size_t out_cap, int32_t* err) {
    if (err) *err = 0;
    NtfsHandle* nh = (NtfsHandle*)(uintptr_t)handle;
    if (!nh || out == NULL) { if (err) *err = ERROR_INVALID_PARAMETER; return -2; }
    size_t used = 0;
    while (nh->next_record < nh->total_records) {
        uint64_t rec_no = nh->next_record;
        uint64_t off = rec_no * (uint64_t)nh->record_size;
        if (!nh->chunk_valid || off < nh->chunk_start || off + nh->record_size > nh->chunk_start + nh->chunk_len) {
            if (!ntfs_load_chunk(nh, off)) {
                if (nh->last_error != 0) { if (err) *err = nh->last_error; return -2; }
                break;
            }
            if (off < nh->chunk_start || off + nh->record_size > nh->chunk_start + nh->chunk_len) break;
        }
        const uint8_t* raw = nh->chunk + (size_t)(off - nh->chunk_start);
        if (used + BROOT_MFT_HEADER + BROOT_MAX_NAME > out_cap) {
            return used > 0 ? (int64_t)used : -1;
        }
        int64_t n = bloodroot_ntfs_parse_record(raw, nh->record_size, (uint32_t)rec_no, out + used, out_cap - used);
        if (n < 0) return used > 0 ? (int64_t)used : -1;
        if (n > 0) used += (size_t)n;
        nh->next_record++;
    }
    return (int64_t)used;
}

int64_t bloodroot_ntfs_record(uint64_t handle, uint64_t file_ref, uint8_t* out, size_t out_cap, int32_t* err) {
    if (err) *err = 0;
    NtfsHandle* nh = (NtfsHandle*)(uintptr_t)handle;
    if (!nh || out == NULL) { if (err) *err = ERROR_INVALID_PARAMETER; return -2; }
    size_t out_sz = 16u + (size_t)nh->record_size + 1024u;
    uint8_t* buf = (uint8_t*)malloc(out_sz);
    if (!buf) { if (err) *err = ERROR_NOT_ENOUGH_MEMORY; return -2; }
    NTFS_FILE_RECORD_INPUT_BUFFER in;
    in.FileReferenceNumber.QuadPart = (LONGLONG)file_ref;
    DWORD got = 0;
    if (!DeviceIoControl(nh->volume, FSCTL_GET_NTFS_FILE_RECORD, &in, sizeof(in), buf, (DWORD)out_sz, &got, NULL)) {
        int32_t e = (int32_t)GetLastError();
        free(buf);
        if (e == ERROR_FILE_NOT_FOUND || e == ERROR_FILE_CORRUPT || e == ERROR_INVALID_PARAMETER) return 0;
        if (err) *err = e;
        return -2;
    }
    NTFS_FILE_RECORD_OUTPUT_BUFFER* rec_out = (NTFS_FILE_RECORD_OUTPUT_BUFFER*)buf;
    size_t rec_off = offsetof(NTFS_FILE_RECORD_OUTPUT_BUFFER, FileRecordBuffer);
    size_t rec_len = rec_out->FileRecordLength;
    if (got < rec_off || rec_len < 48u || rec_off + rec_len > got) { free(buf); return 0; }
    uint32_t rec_no = (uint32_t)(file_ref & 0x0000FFFFFFFFFFFFULL);
    int64_t n = bloodroot_ntfs_parse_record(buf + rec_off, rec_len, rec_no, out, out_cap);
    free(buf);
    return n;
}

int32_t bloodroot_ntfs_usn_state(uint64_t handle, BloodrootUsnState* out) {
    NtfsHandle* nh = (NtfsHandle*)(uintptr_t)handle;
    if (!nh || out == NULL) return ERROR_INVALID_PARAMETER;
    USN_JOURNAL_DATA_V0 jd;
    DWORD got = 0;
    if (!DeviceIoControl(nh->volume, FSCTL_QUERY_USN_JOURNAL, NULL, 0, &jd, sizeof(jd), &got, NULL)) {
        return (int32_t)GetLastError();
    }
    out->journal_id = jd.UsnJournalID;
    out->next_usn = jd.NextUsn;
    return 0;
}

int64_t bloodroot_ntfs_usn_changes(uint64_t handle, BloodrootUsnState* state, uint8_t* out, size_t out_cap, int32_t* err) {
    if (err) *err = 0;
    NtfsHandle* nh = (NtfsHandle*)(uintptr_t)handle;
    if (!nh || state == NULL || out == NULL) { if (err) *err = ERROR_INVALID_PARAMETER; return -2; }
    size_t buf_sz = 256u * 1024u;
    uint8_t* buf = (uint8_t*)malloc(buf_sz);
    if (!buf) { if (err) *err = ERROR_NOT_ENOUGH_MEMORY; return -2; }
    READ_USN_JOURNAL_DATA_V0 rd;
    memset(&rd, 0, sizeof(rd));
    rd.StartUsn = (USN)state->next_usn;
    rd.ReasonMask = 0xFFFFFFFFu;
    rd.ReturnOnlyOnClose = 0;
    rd.Timeout = 0;
    rd.BytesToWaitFor = 0;
    rd.UsnJournalID = (DWORDLONG)state->journal_id;
    DWORD got = 0;
    if (!DeviceIoControl(nh->volume, FSCTL_READ_USN_JOURNAL, &rd, sizeof(rd), buf, (DWORD)buf_sz, &got, NULL)) {
        if (err) *err = (int32_t)GetLastError();
        free(buf);
        return -2;
    }
    if (got < 8u) { free(buf); return 0; }
    uint64_t next_usn = rd64(buf);
    size_t used = 0;
    size_t off = 8u;
    while (off + 60u <= got) {
        uint32_t rec_len = rd32(buf + off);
        if (rec_len < 60u || off + rec_len > got) break;
        uint16_t major = rd16(buf + off + 4u);
        uint64_t file_ref = 0, parent_ref = 0;
        uint32_t reason = 0, attrs = 0;
        uint16_t name_len = 0, name_off = 0;
        if (major == 2u) {
            file_ref = rd64(buf + off + 8u);
            parent_ref = rd64(buf + off + 16u);
            reason = rd32(buf + off + 40u);
            attrs = rd32(buf + off + 52u);
            name_len = rd16(buf + off + 56u);
            name_off = rd16(buf + off + 58u);
        } else if (major == 3u) {
            if (rec_len < 76u) break;
            file_ref = rd64(buf + off + 8u);
            parent_ref = rd64(buf + off + 24u);
            reason = rd32(buf + off + 56u);
            attrs = rd32(buf + off + 68u);
            name_len = rd16(buf + off + 72u);
            name_off = rd16(buf + off + 74u);
        } else {
            off += rec_len;
            continue;
        }
        if (name_len == 0u || (size_t)name_off + (size_t)name_len * 2u > rec_len) { off += rec_len; continue; }
        char utf8[BROOT_MAX_NAME];
        int n = ntfs_utf16_to_utf8(buf + off + name_off, name_len / 2u, utf8, sizeof(utf8));
        if (n > 0) {
            if (used + BROOT_USN_HEADER + (size_t)n > out_cap) { free(buf); return -1; }
            BloodrootUsnEntry hdr;
            memset(&hdr, 0, sizeof(hdr));
            hdr.file_ref = file_ref;
            hdr.parent_ref = parent_ref;
            hdr.reason = reason;
            hdr.attrs = attrs;
            hdr.name_len = (uint16_t)n;
            memcpy(out + used, &hdr, BROOT_USN_HEADER);
            memcpy(out + used + BROOT_USN_HEADER, utf8, (size_t)n);
            used += BROOT_USN_HEADER + (size_t)n;
        }
        off += rec_len;
    }
    state->next_usn = next_usn;
    free(buf);
    return (int64_t)used;
}

