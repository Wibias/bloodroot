// ntfs_record.c - parses NTFS FILE records and streams them from $MFT.
//
// Part of the Bloodroot Index extension. Every structure offset is validated
// against the record length before it is read; malformed records are skipped
// and errors return to Blood as Win32 codes.

#include "ntfs.h"
#include <stdlib.h>
#include <string.h>

static uint64_t ntfs_local_unix_time(uint64_t filetime) {
    if (filetime == 0u) return 0u;
    FILETIME utc;
    utc.dwLowDateTime = (DWORD)(filetime & 0xFFFFFFFFu);
    utc.dwHighDateTime = (DWORD)(filetime >> 32u);
    FILETIME local;
    if (!FileTimeToLocalFileTime(&utc, &local)) return 0u;
    ULARGE_INTEGER ticks;
    ticks.LowPart = local.dwLowDateTime;
    ticks.HighPart = local.dwHighDateTime;
    const uint64_t epoch = 116444736000000000ULL;
    if (ticks.QuadPart <= epoch) return 0u;
    return (uint64_t)((ticks.QuadPart - epoch) / 10000000ULL);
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
int ntfs_fixup(uint8_t* rec, size_t len) {
    if (len < 48u) return 0;
    uint16_t usa_off = ntfs_rd16(rec + 4);
    uint16_t usa_cnt = ntfs_rd16(rec + 6);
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
int ntfs_parse_runs(const uint8_t* rec, size_t len, NtfsRun* runs, uint32_t max_runs, uint64_t* data_size, int* resident) {
    if (len < 48u || memcmp(rec, "FILE", 4) != 0) return -1;
    uint16_t first = ntfs_rd16(rec + 0x14);
    uint32_t used = ntfs_rd32(rec + 0x18);
    if (used < 48u || used > len) used = (uint32_t)len;
    size_t off = first;
    if (off >= used) return -1;
    int count = 0;
    while (off + 4u <= used) {
        uint32_t type = ntfs_rd32(rec + off);
        if (type == 0xFFFFFFFFu) break;
        uint32_t alen = ntfs_rd32(rec + off + 4u);
        if (alen < 16u || off + alen > used) break;
        if (type == 0x80u && rec[off + 9u] == 0u) {
            if (rec[off + 8u] == 0u) {
                if (alen >= 24u) {
                    uint32_t vlen = ntfs_rd32(rec + off + 16u);
                    if (data_size) *data_size = vlen;
                    if (resident) *resident = 1;
                    return 0;
                }
            } else if (alen >= 64u) {
                uint64_t start_vcn = ntfs_rd64(rec + off + 16u);
                uint16_t run_off = ntfs_rd16(rec + off + 32u);
                if (data_size) *data_size = ntfs_rd64(rec + off + 48u);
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

int ntfs_utf16_to_utf8(const uint8_t* src, size_t units, char* out, size_t out_cap) {
    if (units == 0u || units > 255u) return 0;
    int ascii = 1;
    for (size_t i = 0; i < units; i++) {
        if (src[i * 2u + 1u] != 0u || (src[i * 2u] & 0x80u) != 0u) { ascii = 0; break; }
    }
    if (ascii) {
        if (out_cap < units) return 0;
        for (size_t i = 0; i < units; i++) out[i] = (char)src[i * 2u];
        return (int)units;
    }
    wchar_t wbuf[256];
    for (size_t i = 0; i < units; i++) wbuf[i] = (wchar_t)ntfs_rd16(src + i * 2u);
    int n = WideCharToMultiByte(CP_UTF8, 0, wbuf, (int)units, out, (int)out_cap, NULL, NULL);
    return n > 0 ? n : 0;
}

static int ntfs_read_volume(NtfsHandle* nh, uint64_t offset, uint8_t* dst, size_t len) {
    if (!nh || nh->volume == INVALID_HANDLE_VALUE) return 0;
    LARGE_INTEGER pos;
    pos.QuadPart = (LONGLONG)offset;
    if (!SetFilePointerEx(nh->volume, pos, NULL, FILE_BEGIN)) return 0;
    size_t done = 0u;
    while (done < len) {
        DWORD got = 0u;
        size_t left = len - done;
        DWORD want = (DWORD)(left > 0x100000u ? 0x100000u : left);
        if (!ReadFile(nh->volume, dst + done, want, &got, NULL) || got == 0u) return 0;
        done += got;
    }
    return 1;
}

// Reads a non-resident attribute with unnamed data (used for $ATTRIBUTE_LIST)
// into out. Reads aligned clusters from the volume and copies real_size bytes.
static int ntfs_read_nonresident(NtfsHandle* nh, const uint8_t* attr, size_t attr_len,
                                 uint8_t* out, size_t need) {
    if (!nh || attr_len < 64u || need == 0u || nh->cluster == 0u) return 0;
    uint16_t run_off = ntfs_rd16(attr + 32u);
    if (run_off < 64u || run_off > attr_len) return 0;
    uint8_t* cluster_buf = (uint8_t*)malloc(nh->cluster);
    if (!cluster_buf) return 0;
    size_t pos = run_off, done = 0u;
    int64_t lcn = 0;
    int ok = 0;
    while (pos < attr_len && done < need) {
        uint8_t hdr = attr[pos++];
        if (hdr == 0u) break;
        unsigned lsz = hdr & 0x0Fu, osz = (hdr >> 4u) & 0x0Fu;
        if (lsz == 0u || lsz > 8u || osz > 8u || pos + lsz + osz > attr_len) goto done;
        uint64_t clusters = 0u;
        for (unsigned i = 0; i < lsz; i++) clusters |= (uint64_t)attr[pos + i] << (8u * i);
        pos += lsz;
        int sparse = osz == 0u;
        if (!sparse) {
            lcn += rdi(attr + pos, osz);
            pos += osz;
            if (lcn < 0) goto done;
        }
        if (clusters == 0u) goto done;
        if (clusters > (UINT64_MAX / nh->cluster)) goto done;
        uint64_t run_bytes = clusters * (uint64_t)nh->cluster;
        while (run_bytes > 0u && done < need) {
            size_t take = (size_t)(run_bytes > (uint64_t)nh->cluster ? nh->cluster : run_bytes);
            if (take > need - done) take = need - done;
            if (sparse) {
                memset(out + done, 0, take);
            } else {
                if (!ntfs_read_volume(nh, (uint64_t)lcn * (uint64_t)nh->cluster, cluster_buf, nh->cluster)) goto done;
                memcpy(out + done, cluster_buf, take);
                lcn++;
            }
            done += take;
            run_bytes -= take;
        }
    }
    ok = done >= need;
done:
    free(cluster_buf);
    return ok;
}

static int ntfs_attr_list_bytes(NtfsHandle* nh, const uint8_t* rec, size_t rec_len,
                                size_t attr_off, size_t attr_len, uint8_t** out, size_t* out_len) {
    if (!nh || attr_len < 16u || attr_off + attr_len > rec_len) return 0;
    const uint8_t* attr = rec + attr_off;
    if (attr[8] == 0u) {
        if (attr_len < 24u) return 0;
        uint32_t vlen = ntfs_rd32(attr + 16u);
        uint16_t voff = ntfs_rd16(attr + 20u);
        if (vlen == 0u || vlen > 0x100000u || voff < 24u || (size_t)voff + vlen > attr_len) return 0;
        uint8_t* buf = (uint8_t*)malloc(vlen);
        if (!buf) return 0;
        memcpy(buf, attr + voff, vlen);
        *out = buf;
        *out_len = vlen;
        return 1;
    }
    if (attr_len < 64u || ntfs_rd64(attr + 16u) != 0u) return 0;
    uint64_t real_size = ntfs_rd64(attr + 48u);
    if (real_size == 0u || real_size > 0x100000u) return 0;
    uint8_t* buf = (uint8_t*)malloc((size_t)real_size);
    if (!buf) return 0;
    if (!ntfs_read_nonresident(nh, attr, attr_len, buf, (size_t)real_size)) { free(buf); return 0; }
    *out = buf;
    *out_len = (size_t)real_size;
    return 1;
}

static int ntfs_fetch_record_bytes(NtfsHandle* nh, uint64_t record_no, uint8_t** out, size_t* out_len) {
    if (!nh || nh->volume == INVALID_HANDLE_VALUE || record_no > 0xFFFFFFFFu) return 0;
    size_t cap = 16u + (size_t)nh->record_size + 1024u;
    uint8_t* buf = (uint8_t*)malloc(cap);
    if (!buf) return 0;
    NTFS_FILE_RECORD_INPUT_BUFFER in;
    memset(&in, 0, sizeof(in));
    in.FileReferenceNumber.QuadPart = (LONGLONG)record_no;
    DWORD got = 0u;
    if (!DeviceIoControl(nh->volume, FSCTL_GET_NTFS_FILE_RECORD, &in, sizeof(in), buf, (DWORD)cap, &got, NULL)) {
        free(buf);
        return 0;
    }
    size_t rec_off = offsetof(NTFS_FILE_RECORD_OUTPUT_BUFFER, FileRecordBuffer);
    NTFS_FILE_RECORD_OUTPUT_BUFFER* rec_out = (NTFS_FILE_RECORD_OUTPUT_BUFFER*)buf;
    size_t len = rec_out->FileRecordLength;
    if (got < rec_off || len < 48u || rec_off + len > got || len > (size_t)nh->record_size + 64u) {
        free(buf);
        return 0;
    }
    uint8_t* rec = (uint8_t*)malloc(len);
    if (!rec) { free(buf); return 0; }
    memcpy(rec, buf + rec_off, len);
    free(buf);
    if (!ntfs_fixup(rec, len)) { free(rec); return 0; }
    *out = rec;
    *out_len = len;
    return 1;
}

static int ntfs_record_data_size(const uint8_t* rec, size_t len, uint64_t* size_out) {
    if (len < 48u || memcmp(rec, "FILE", 4) != 0) return 0;
    if ((ntfs_rd16(rec + 0x16) & 1u) == 0u) return 0;
    uint16_t first = ntfs_rd16(rec + 0x14);
    uint32_t used = ntfs_rd32(rec + 0x18);
    if (used < 48u || used > len) used = (uint32_t)len;
    size_t off = first;
    while (off + 4u <= used) {
        uint32_t type = ntfs_rd32(rec + off);
        if (type == 0xFFFFFFFFu) break;
        uint32_t alen = ntfs_rd32(rec + off + 4u);
        if (alen < 16u || off + alen > used) break;
        if (type == 0x80u && rec[off + 9u] == 0u) {
            if (rec[off + 8u] == 0u) {
                if (alen >= 24u) { *size_out = ntfs_rd32(rec + off + 16u); return 1; }
            } else if (alen >= 64u) {
                *size_out = ntfs_rd64(rec + off + 48u);
                return 1;
            }
        }
        off += alen;
    }
    return 0;
}

static int ntfs_resolve_data_size(NtfsHandle* nh, const uint8_t* rec, size_t rec_len,
                                  size_t list_off, size_t list_len, uint32_t base_record,
                                  uint64_t* size_out) {
    uint8_t* list = NULL;
    size_t list_bytes = 0u;
    if (!ntfs_attr_list_bytes(nh, rec, rec_len, list_off, list_len, &list, &list_bytes)) return 0;
    int ok = 0;
    size_t pos = 0u;
    while (pos + 26u <= list_bytes) {
        uint32_t etype = ntfs_rd32(list + pos);
        uint16_t elen = ntfs_rd16(list + pos + 4u);
        if (elen < 26u || pos + elen > list_bytes) break;
        uint8_t nlen = list[pos + 6u];
        uint64_t start_vcn = ntfs_rd64(list + pos + 8u);
        uint64_t base_ref = ntfs_rd64(list + pos + 16u) & 0x0000FFFFFFFFFFFFULL;
        if (etype == 0x80u && nlen == 0u && start_vcn == 0u && base_ref != (uint64_t)base_record) {
            uint8_t* ext = NULL;
            size_t ext_len = 0u;
            if (ntfs_fetch_record_bytes(nh, base_ref, &ext, &ext_len)) {
                uint64_t sz = 0u;
                if (ntfs_record_data_size(ext, ext_len, &sz)) { *size_out = sz; ok = 1; }
                free(ext);
            }
            if (ok) break;
        }
        pos += elen;
    }
    free(list);
    return ok;
}

// Parses one MFT record. Writes one packed BloodrootMftEntry plus UTF-8 name
// per non-DOS $FILE_NAME attribute (the first is the primary name, byte 5 of
// the header is 1 for additional hard-link names). Returns bytes written
// (0 when the record is unused, an extension record, or has no name), or -1
// when out is too small.
// kind_filter: 0 = files and directories, 1 = directories only (primary
// name), 2 = files only (all hard-link names), 3 = primary directories plus
// all file names (the scanner's single-pass filter). Filtering exits as soon
// as the first $FILE_NAME reveals a record of the other kind.
static int64_t parse_record_ex(NtfsHandle* nh, const uint8_t* raw, size_t raw_len, uint32_t record_no,
                               uint8_t* out, size_t out_cap, uint32_t kind_filter) {
    if (raw == NULL || raw_len < 48u || memcmp(raw, "FILE", 4) != 0) return 0;
    // The record flags and base-record reference live in the first sector
    // header, outside the bytes replaced by the update sequence array.
    if ((ntfs_rd16(raw + 0x16) & 1u) == 0u || ntfs_rd64(raw + 0x20) != 0u) return 0;
    uint8_t stack_buf[4096];
    uint8_t* rec = raw_len <= sizeof(stack_buf) ? stack_buf : (uint8_t*)malloc(raw_len);
    if (!rec) return 0;
    memcpy(rec, raw, raw_len);
    int64_t result = 0;
    if (!ntfs_fixup(rec, raw_len)) goto done;
    uint16_t first = ntfs_rd16(rec + 0x14);
    uint32_t used = ntfs_rd32(rec + 0x18);
    if (used < 48u || used > raw_len) used = (uint32_t)raw_len;
    uint64_t data_size = 0;
    int data_found = 0;
    const uint8_t* names[64];
    uint16_t units[64];
    uint8_t ns[64];
    uint64_t parents[64];
    uint64_t fnsizes[64];
    uint32_t fattrs[64];
    uint64_t fnmodified[64];
    int nnames = 0;
    size_t attr_list_off = 0u, attr_list_len = 0u;
    size_t off = first;
    while (off + 4u <= used) {
        uint32_t type = ntfs_rd32(rec + off);
        if (type == 0xFFFFFFFFu) break;
        uint32_t alen = ntfs_rd32(rec + off + 4u);
        if (alen < 16u || off + alen > used) break;
        if (type == 0x80u && rec[off + 9u] == 0u && !data_found) {
            if (rec[off + 8u] == 0u) {
                if (alen >= 24u) { data_size = ntfs_rd32(rec + off + 16u); data_found = 1; }
            } else if (alen >= 64u) {
                data_size = ntfs_rd64(rec + off + 48u); data_found = 1;
            }
        } else if (type == 0x30u && rec[off + 8u] == 0u) {
            uint32_t vlen = ntfs_rd32(rec + off + 16u);
            uint16_t voff = ntfs_rd16(rec + off + 20u);
            if (voff >= 24u && (size_t)voff + 0x42u <= alen && vlen >= 0x42u && (size_t)voff + vlen <= alen) {
                const uint8_t* v = rec + off + voff;
                uint8_t fn_len = v[0x40];
                uint8_t fn_ns = v[0x41];
                if (fn_len > 0u && fn_len <= 255u && 0x42u + (size_t)fn_len * 2u <= vlen && fn_ns != 2u && nnames < 64) {
                    uint32_t fn_attrs = ntfs_rd32(v + 0x38);
                    if (nnames == 0 && kind_filter != 0u) {
                        int is_dir = (fn_attrs & (FILE_ATTRIBUTE_DIRECTORY | 0x10000000u)) != 0u;
                        if ((kind_filter == 1u && !is_dir) || (kind_filter == 2u && is_dir)) goto done;
                    }
                    names[nnames] = v + 0x42;
                    units[nnames] = fn_len;
                    ns[nnames] = fn_ns;
                    parents[nnames] = ntfs_rd64(v);
                    fnsizes[nnames] = ntfs_rd64(v + 0x30);
                    fattrs[nnames] = fn_attrs;
                    fnmodified[nnames] = ntfs_local_unix_time(ntfs_rd64(v + 0x10));
                    nnames++;
                    if (kind_filter == 3u && (fn_attrs & (FILE_ATTRIBUTE_DIRECTORY | 0x10000000u)) != 0u) break;
                }
            }
        } else if (type == 0x20u && attr_list_len == 0u) {
            attr_list_off = off;
            attr_list_len = alen;
        }
        off += alen;
    }
    if (nnames == 0) goto done;
    if (!data_found && attr_list_len > 0u && nh != NULL) {
        int is_dir = (fattrs[0] & (FILE_ATTRIBUTE_DIRECTORY | 0x10000000u)) != 0u;
        uint64_t resolved = 0u;
        if (!is_dir && ntfs_resolve_data_size(nh, rec, raw_len, attr_list_off, attr_list_len,
                                              record_no, &resolved)) {
            data_size = resolved;
            data_found = 1;
        }
    }
    for (int i = 1; i < nnames; i++) {
        if (ns[0] == 0u && (ns[i] == 1u || ns[i] == 3u)) {
            const uint8_t* tp = names[0]; names[0] = names[i]; names[i] = tp;
            uint16_t tu = units[0]; units[0] = units[i]; units[i] = tu;
            uint8_t tn = ns[0]; ns[0] = ns[i]; ns[i] = tn;
            uint64_t t64 = parents[0]; parents[0] = parents[i]; parents[i] = t64;
            t64 = fnsizes[0]; fnsizes[0] = fnsizes[i]; fnsizes[i] = t64;
            t64 = fnmodified[0]; fnmodified[0] = fnmodified[i]; fnmodified[i] = t64;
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
                    if (ntfs_rd16(names[i] + (size_t)k * 2u) != ntfs_rd16(names[j] + (size_t)k * 2u)) { same = 0; break; }
                }
                if (same) names[j] = NULL;
            }
        }
    }
    int64_t written = 0;
    int primary = 0;
    for (int i = 0; i < nnames; i++) {
        if (names[i] == NULL) continue;
        // On disk the directory bit in a $FILE_NAME attribute is
        // 0x10000000 (FILE_ATTRIBUTE_DIRECTORY as exposed by Win32 is
        // 0x10, which older synthetic fixtures used). Accept both.
        int is_dir = (fattrs[i] & (FILE_ATTRIBUTE_DIRECTORY | 0x10000000u)) != 0u;
        if (kind_filter == 1u && !is_dir) continue;
        if (kind_filter == 2u && is_dir) continue;
        if (kind_filter == 1u && primary) break;
        char utf8[BROOT_MAX_NAME];
        int n = ntfs_utf16_to_utf8(names[i], units[i], utf8, sizeof(utf8));
        if (n <= 0) continue;
        if (out == NULL || out_cap < (size_t)written + BROOT_MFT_HEADER + (size_t)n) { result = -1; goto done; }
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
        hdr.modified = fnmodified[i];
        memcpy(out + written, &hdr, BROOT_MFT_HEADER);
        memcpy(out + written + BROOT_MFT_HEADER, utf8, (size_t)n);
        written += (int64_t)(BROOT_MFT_HEADER + (size_t)n);
    }
    result = written;
done:
    if (rec != stack_buf) free(rec);
    return result;
}

int64_t bloodroot_ntfs_parse_record(const uint8_t* raw, size_t raw_len, uint32_t record_no, uint8_t* out, size_t out_cap) {
    return parse_record_ex(NULL, raw, raw_len, record_no, out, out_cap, 0u);
}

// Streams the next batch of in-use MFT records packed as BloodrootMftEntry
// records. Returns bytes written (0 at end), -1 when out is too small (the
// same records are retried), or -2 with err set on I/O failure.
static int64_t mft_next_ex(uint64_t handle, uint8_t* out, size_t out_cap, int32_t* err, uint32_t kind_filter) {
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
        int64_t n = parse_record_ex(nh, raw, nh->record_size, (uint32_t)rec_no, out + used, out_cap - used, kind_filter);
        if (n < 0) return used > 0 ? (int64_t)used : -1;
        if (n > 0) used += (size_t)n;
        nh->next_record++;
    }
    return (int64_t)used;
}

int64_t bloodroot_ntfs_mft_next_filtered(uint64_t handle, uint8_t* out, size_t out_cap, int32_t* err, uint32_t kind_filter) {
    return mft_next_ex(handle, out, out_cap, err, kind_filter);
}

int64_t bloodroot_ntfs_mft_next(uint64_t handle, uint8_t* out, size_t out_cap, int32_t* err) {
    return mft_next_ex(handle, out, out_cap, err, 0u);
}

int64_t bloodroot_ntfs_record(uint64_t handle, uint64_t file_ref, uint8_t* out, size_t out_cap, int32_t* err) {
    if (err) *err = 0;
    NtfsHandle* nh = (NtfsHandle*)(uintptr_t)handle;
    if (!nh || out == NULL) { if (err) *err = ERROR_INVALID_PARAMETER; return -2; }
    size_t out_sz = 16u + (size_t)nh->record_size + 1024u;
    uint8_t* buf = (uint8_t*)malloc(out_sz);
    if (!buf) { if (err) *err = ERROR_NOT_ENOUGH_MEMORY; return -2; }
    NTFS_FILE_RECORD_INPUT_BUFFER in;
    // FSCTL_GET_NTFS_FILE_RECORD addresses the 48-bit record number; USN
    // journals also carry a 16-bit sequence number in the upper bits.
    uint64_t rec_no = file_ref & 0x0000FFFFFFFFFFFFULL;
    in.FileReferenceNumber.QuadPart = (LONGLONG)rec_no;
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
    int64_t n = parse_record_ex(nh, buf + rec_off, rec_len, (uint32_t)rec_no, out, out_cap, 0u);
    free(buf);
    return n;
}

