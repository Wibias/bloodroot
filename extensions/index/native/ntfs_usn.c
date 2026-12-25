// ntfs_usn.c - reads the NTFS USN journal for incremental index updates.
//
// Part of the Bloodroot Index extension. Queries the journal state and reads
// change records packed as BloodrootUsnEntry; every USN record is validated
// against the buffer length before its fields are used.

#include "ntfs.h"
#include <stdlib.h>
#include <string.h>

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
    // Request USN_RECORD_V2 explicitly. Newer Windows versions can return
    // version 4 records by default, whose header layout differs and would make
    // the V2/V3 unpacking below silently skip every change.
    READ_USN_JOURNAL_DATA_V1 rd;
    memset(&rd, 0, sizeof(rd));
    rd.StartUsn = (USN)state->next_usn;
    rd.ReasonMask = 0xFFFFFFFFu;
    rd.ReturnOnlyOnClose = 0;
    rd.Timeout = 0;
    rd.BytesToWaitFor = 0;
    rd.UsnJournalID = (DWORDLONG)state->journal_id;
    rd.MinMajorVersion = 2u;
    rd.MaxMajorVersion = 2u;
    DWORD got = 0;
    if (!DeviceIoControl(nh->volume, FSCTL_READ_USN_JOURNAL, &rd, sizeof(rd), buf, (DWORD)buf_sz, &got, NULL)) {
        if (err) *err = (int32_t)GetLastError();
        free(buf);
        return -2;
    }
    if (got < 8u) { free(buf); return 0; }
    uint64_t next_usn = ntfs_rd64(buf);
    size_t used = 0;
    size_t off = 8u;
    while (off + 60u <= got) {
        uint32_t rec_len = ntfs_rd32(buf + off);
        if (rec_len < 60u || off + rec_len > got) break;
        uint16_t major = ntfs_rd16(buf + off + 4u);
        uint64_t file_ref = 0, parent_ref = 0;
        uint32_t reason = 0, attrs = 0;
        uint16_t name_len = 0, name_off = 0;
        if (major == 2u) {
            file_ref = ntfs_rd64(buf + off + 8u);
            parent_ref = ntfs_rd64(buf + off + 16u);
            reason = ntfs_rd32(buf + off + 40u);
            attrs = ntfs_rd32(buf + off + 52u);
            name_len = ntfs_rd16(buf + off + 56u);
            name_off = ntfs_rd16(buf + off + 58u);
        } else if (major == 3u) {
            if (rec_len < 76u) break;
            file_ref = ntfs_rd64(buf + off + 8u);
            parent_ref = ntfs_rd64(buf + off + 24u);
            reason = ntfs_rd32(buf + off + 56u);
            attrs = ntfs_rd32(buf + off + 68u);
            name_len = ntfs_rd16(buf + off + 72u);
            name_off = ntfs_rd16(buf + off + 74u);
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

