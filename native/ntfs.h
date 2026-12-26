#ifndef BLOODROOT_NTFS_H
#define BLOODROOT_NTFS_H

#include <windows.h>
#include <winioctl.h>
#include <stddef.h>
#include <stdint.h>

#define BROOT_MFT_HEADER 48u
#define BROOT_USN_HEADER 32u
#define BROOT_MAX_RUNS 4096u
#define BROOT_MAX_NAME 1024u

typedef struct {
    uint32_t record;
    uint8_t kind;       // 0 = file, 1 = directory
    uint8_t pad[3];     // pad[0] = 1 for an additional hard-link name
    uint64_t file_ref;
    uint64_t parent_ref;
    uint64_t size;
    uint32_t attrs;
    uint16_t name_len;
    uint16_t pad2;
    uint64_t modified;  // last-write time as local Unix seconds, 0 when unknown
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

static inline uint16_t ntfs_rd16(const uint8_t* p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static inline uint32_t ntfs_rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint64_t ntfs_rd64(const uint8_t* p) {
    return (uint64_t)ntfs_rd32(p) | ((uint64_t)ntfs_rd32(p + 4) << 32);
}

int ntfs_fixup(uint8_t* rec, size_t len);
int ntfs_parse_runs(const uint8_t* rec, size_t len, NtfsRun* runs, uint32_t max_runs, uint64_t* data_size, int* resident);
int ntfs_utf16_to_utf8(const uint8_t* src, size_t units, char* out, size_t out_cap);
int ntfs_volume_paths(const uint16_t* root, size_t root_len, wchar_t* volume_path, wchar_t* root_path);
int ntfs_load_chunk(NtfsHandle* nh, uint64_t stream_offset);

#endif

