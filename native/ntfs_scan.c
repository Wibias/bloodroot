// native/ntfs_scan.c - build an Explore snapshot straight from the NTFS MFT.
//
// One read-only MFT pass collects directory records and spills compact file
// entries to an auto-deleted temp file, avoiding a second multi-GB raw MFT
// read. Directories are created parent-before-child, then the spill is
// replayed into the writer and directory sizes aggregate bottom-up. If the
// spill cannot be created, written or replayed cleanly, the proven two-pass
// reader is used instead. The tree writer stays single-threaded here.

#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "ntfs.h"

#define BROOT_RECORD_MASK 0x0000FFFFFFFFFFFFULL
#define BROOT_SKIP_NODE 0xFFFFFFFEu
#define BROOT_MAX_CHAIN 257u
#define BROOT_MFT_BATCH (256u * 1024u)

extern uint64_t bloodroot_ntfs_open(const uint16_t* root, size_t root_len, int32_t* err);
extern void bloodroot_ntfs_close(uint64_t handle);
extern void bloodroot_ntfs_rewind(uint64_t handle);
extern int64_t bloodroot_ntfs_mft_next_filtered(uint64_t handle, uint8_t* out, size_t out_cap, int32_t* err, uint32_t kind_filter);
extern uint64_t bloodroot_tree_writer_node(uint64_t handle, const uint8_t* name, size_t name_len,
    uint32_t kind, uint32_t parent, uint64_t size, uint64_t items, uint64_t modified);
extern int32_t bloodroot_tree_writer_set_size_items(uint64_t handle, uint32_t ix, uint64_t size, uint64_t items);
extern int32_t bloodroot_tree_writer_set_allocated(uint64_t handle, uint32_t ix, uint64_t allocated);
extern int64_t bloodroot_tree_writer_spill_file(uint64_t writer);
extern uint32_t bloodroot_tree_writer_node_count(uint64_t handle);
extern int32_t bloodroot_tree_writer_node_parent(uint64_t handle, uint32_t ix, uint32_t* parent);
extern int32_t bloodroot_tree_writer_node_info(uint64_t handle, uint32_t ix, uint32_t* parent, uint64_t* size);
extern int32_t bloodroot_ntfs_info(uint64_t handle, BloodrootNtfsInfo* out);
extern int32_t bloodroot_tree_writer_finish_dir(uint64_t handle, uint32_t ix, uint64_t size, uint64_t items,
    const uint64_t* kids, size_t count);

typedef struct {
    uint64_t record;
    uint64_t parent;
    uint64_t modified;
    uint32_t name_off;
    uint32_t name_len;
    uint32_t node_ix;
} MftDir;

typedef struct {
    uint8_t* bytes;
    size_t len;
    size_t cap;
} Arena;

typedef struct {
    uint64_t writer;
    MftDir* dirs;
    size_t dir_count;
    const Arena* names;
    uint32_t* dir_map;
    uint32_t dir_map_mask;
    uint64_t* dir_size;
    uint64_t* dir_items;
    uint64_t* dir_alloc;
    uint32_t* direct_children;
    uint32_t dir_nodes;
    uint64_t files;
    uint64_t bytes;
    uint64_t cluster;
} MftScan;

typedef struct {
    uint64_t size;
    uint64_t ix;
} MftKid;

// Compact file records (packed BloodrootMftEntry + UTF-8 name) held in an
// auto-deleted temp file while the raw $MFT is read once. The path lives next
// to the tree writer's temporary files, so it uses the same fast volume and
// disappears when the handle closes, even if the process exits unexpectedly.
typedef struct {
    HANDLE file;
    uint8_t* buf;
    size_t len;
    size_t cap;
    uint64_t written;
} MftSpill;

static int spill_flush(MftSpill* sp) {
    if (!sp || sp->file == INVALID_HANDLE_VALUE || !sp->buf) return 0;
    size_t at = 0u;
    while (at < sp->len) {
        DWORD wrote = 0u;
        DWORD want = (DWORD)((sp->len - at) > 0x7fffffffu ? 0x7fffffffu : (sp->len - at));
        if (!WriteFile(sp->file, sp->buf + at, want, &wrote, NULL) || wrote == 0u) return 0;
        at += (size_t)wrote;
    }
    sp->len = 0u;
    return 1;
}

static int spill_append(MftSpill* sp, const uint8_t* data, size_t len) {
    if (!sp || sp->file == INVALID_HANDLE_VALUE || !sp->buf) return 0;
    while (len > 0u) {
        size_t space = sp->cap - sp->len;
        size_t take = len < space ? len : space;
        memcpy(sp->buf + sp->len, data, take);
        sp->len += take;
        sp->written += (uint64_t)take;
        data += take;
        len -= take;
        if (sp->len == sp->cap && !spill_flush(sp)) return 0;
    }
    return 1;
}

static int spill_open(MftSpill* sp, uint64_t writer) {
    memset(sp, 0, sizeof(*sp));
    sp->file = INVALID_HANDLE_VALUE;
    int64_t h = bloodroot_tree_writer_spill_file(writer);
    if (h == 0) return 0;
    sp->file = (HANDLE)(uintptr_t)h;
    sp->cap = 1024u * 1024u;
    sp->buf = (uint8_t*)malloc(sp->cap);
    if (!sp->buf) {
        CloseHandle(sp->file);
        sp->file = INVALID_HANDLE_VALUE;
        return 0;
    }
    return 1;
}

static void spill_close(MftSpill* sp) {
    if (!sp) return;
    if (sp->file != INVALID_HANDLE_VALUE && sp->file != NULL) CloseHandle(sp->file);
    free(sp->buf);
    sp->file = INVALID_HANDLE_VALUE;
    sp->buf = NULL;
    sp->len = 0u;
    sp->cap = 0u;
    sp->written = 0u;
}

static uint64_t mft_alloc_bytes(uint64_t size, uint64_t cluster) {
    if (size == 0u) return 0u;
    if (cluster < 512u) cluster = 4096u;
    uint64_t rounded = (size + cluster - 1u) / cluster;
    if (rounded > UINT64_MAX / cluster) return size;
    return rounded * cluster;
}

static void mft_progress_write(uint32_t phase, uint64_t done, uint64_t total,
                               uint64_t files, uint64_t bytes, int force) {
    static ULONGLONG last_tick = 0u;
    ULONGLONG now = GetTickCount64();
    if (!force && now - last_tick < 120u) return;
    last_tick = now;
    wchar_t path[1024];
    DWORD n = GetEnvironmentVariableW(L"BLOODROOT_MFT_PROGRESS", path, 1024u);
    if (n == 0u || n >= 1024u) return;
    char buf[160];
    int len = snprintf(buf, sizeof(buf), "%u|%llu|%llu|%llu|%llu\n",
        phase, (unsigned long long)done, (unsigned long long)total,
        (unsigned long long)files, (unsigned long long)bytes);
    if (len <= 0) return;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD wr = 0u;
    WriteFile(f, buf, (DWORD)len, &wr, NULL);
    CloseHandle(f);
}

static int arena_add(Arena* a, const uint8_t* data, size_t len, uint32_t* off) {
    if (len == 0u || len > 0x7fffffffu) return 0;
    if (a->len + len > a->cap) {
        size_t cap = a->cap ? a->cap : 65536u;
        while (cap < a->len + len) cap *= 2u;
        uint8_t* grown = (uint8_t*)realloc(a->bytes, cap);
        if (!grown) return 0;
        a->bytes = grown;
        a->cap = cap;
    }
    *off = (uint32_t)a->len;
    memcpy(a->bytes + a->len, data, len);
    a->len += len;
    return 1;
}

static int dirs_add(MftDir** dirs, size_t* count, size_t* cap, Arena* arena,
                    uint64_t record, uint64_t parent, uint64_t modified,
                    const uint8_t* name, size_t name_len) {
    if (*count == *cap) {
        size_t next = *cap ? *cap * 2u : 4096u;
        MftDir* grown = (MftDir*)realloc(*dirs, next * sizeof(MftDir));
        if (!grown) return 0;
        *dirs = grown;
        *cap = next;
    }
    uint32_t off = 0u;
    if (!arena_add(arena, name, name_len, &off)) return 0;
    MftDir* d = &(*dirs)[(*count)++];
    d->record = record;
    d->parent = parent;
    d->modified = modified;
    d->name_off = off;
    d->name_len = (uint32_t)name_len;
    d->node_ix = UINT32_MAX;
    return 1;
}

static int dir_record_cmp(const void* left, const void* right) {
    uint64_t a = ((const MftDir*)left)->record;
    uint64_t b = ((const MftDir*)right)->record;
    return (a > b) - (a < b);
}

static int find_dir(const MftDir* dirs, size_t count, uint64_t record) {
    size_t lo = 0u, hi = count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2u;
        uint64_t rec = dirs[mid].record;
        if (rec == record) return (int)mid;
        if (rec < record) lo = mid + 1u; else hi = mid;
    }
    return -1;
}

static int path_next_component(const uint16_t* path, size_t len, size_t* pos,
                               const uint16_t** comp, size_t* comp_len) {
    size_t p = *pos;
    if (p == 0u) {
        if (len < 2u || path[1] != L':') return -1;
        p = 2u;
    }
    for (;;) {
        while (p < len && (path[p] == L'/' || path[p] == L'\\')) p++;
        if (p >= len) { *pos = p; return 0; }
        size_t start = p;
        while (p < len && path[p] != L'/' && path[p] != L'\\') p++;
        size_t n = p - start;
        if (n == 1u && path[start] == L'.') continue;
        if (n == 2u && path[start] == L'.' && path[start + 1u] == L'.') return -1;
        *pos = p;
        *comp = path + start;
        *comp_len = n;
        return 1;
    }
}

static int mft_name_eq(const uint8_t* utf8, size_t utf8_len, const uint16_t* comp, size_t comp_units) {
    if (utf8_len == comp_units) {
        size_t i = 0u;
        while (i < utf8_len && utf8[i] < 0x80u && (uint16_t)utf8[i] == comp[i]) i++;
        if (i == utf8_len) return 1;
    }
    if (utf8_len == 0u || utf8_len > 1020u || comp_units > 1024u) return 0;
    wchar_t wbuf[1024];
    int n = MultiByteToWideChar(CP_UTF8, 0, (const char*)utf8, (int)utf8_len, wbuf, 1024);
    if (n <= 0) return 0;
    return CompareStringOrdinal(wbuf, n, (const wchar_t*)comp, (int)comp_units, TRUE) == CSTR_EQUAL;
}

static int resolve_target_dir(const MftDir* dirs, size_t count, const Arena* names,
                              const uint16_t* root, size_t root_len, uint64_t* target_out) {
    uint64_t current = 5u;
    if (root == NULL || root_len < 2u || root[1] != L':') return 0;
    size_t pos = 0u;
    for (;;) {
        const uint16_t* comp = NULL;
        size_t comp_len = 0u;
        int step = path_next_component(root, root_len, &pos, &comp, &comp_len);
        if (step < 0) return 0;
        if (step == 0) break;
        int found = -1;
        for (size_t i = 0u; i < count; i++) {
            if (dirs[i].record == 5u) continue;
            if ((dirs[i].parent & BROOT_RECORD_MASK) != current) continue;
            if (mft_name_eq(names->bytes + dirs[i].name_off, dirs[i].name_len, comp, comp_len)) {
                found = (int)i;
                break;
            }
        }
        if (found < 0) return 0;
        current = dirs[found].record;
    }
    *target_out = current;
    return 1;
}

static uint32_t dir_hash(uint64_t record) {
    uint32_t h = (uint32_t)record ^ (uint32_t)(record >> 32);
    h ^= h >> 16; h *= 0x7feb352du;
    h ^= h >> 15; h *= 0x846ca68bu;
    return h ^ (h >> 16);
}

static int dir_map_build(MftScan* s) {
    if (s->dir_count > 0x08000000u) return 0;
    size_t cap = 16u;
    while (cap < s->dir_count * 2u) {
        if (cap > 0x40000000u) return 0;
        cap <<= 1u;
    }
    uint32_t* map = (uint32_t*)calloc(cap, sizeof(uint32_t));
    if (!map) return 0;
    uint32_t mask = (uint32_t)(cap - 1u);
    for (size_t i = 0u; i < s->dir_count; i++) {
        uint32_t pos = dir_hash(s->dirs[i].record) & mask;
        while (map[pos] != 0u) pos = (pos + 1u) & mask;
        map[pos] = (uint32_t)(i + 1u);
    }
    s->dir_map = map;
    s->dir_map_mask = mask;
    return 1;
}

static int find_dir_mapped(const MftScan* s, uint64_t record) {
    if (!s->dir_map) return find_dir(s->dirs, s->dir_count, record);
    uint32_t pos = dir_hash(record) & s->dir_map_mask;
    for (;;) {
        uint32_t v = s->dir_map[pos];
        if (v == 0u) return -1;
        if (s->dirs[v - 1u].record == record) return (int)(v - 1u);
        pos = (pos + 1u) & s->dir_map_mask;
    }
}

static uint32_t ensure_dir_node(MftScan* s, size_t idx) {
    MftDir* target = &s->dirs[idx];
    if (target->node_ix != UINT32_MAX) return target->node_ix;
    size_t chain[BROOT_MAX_CHAIN];
    size_t n = 0u;
    size_t cur = idx;
    while (s->dirs[cur].node_ix == UINT32_MAX) {
        if (n >= BROOT_MAX_CHAIN) break;
        chain[n++] = cur;
        uint64_t parent_rec = s->dirs[cur].parent & BROOT_RECORD_MASK;
        if (parent_rec == s->dirs[cur].record) break;
        int parent_idx = find_dir_mapped(s, parent_rec);
        if (parent_idx < 0) break;
        cur = (size_t)parent_idx;
    }
    if (s->dirs[cur].node_ix == UINT32_MAX || s->dirs[cur].node_ix >= BROOT_SKIP_NODE) {
        for (size_t i = 0u; i < n; i++) s->dirs[chain[i]].node_ix = BROOT_SKIP_NODE;
        return BROOT_SKIP_NODE;
    }
    uint32_t parent_node = s->dirs[cur].node_ix;
    while (n > 0u) {
        n--;
        size_t di = chain[n];
        MftDir* d = &s->dirs[di];
        uint64_t ix64 = bloodroot_tree_writer_node(s->writer,
            s->names->bytes + d->name_off, d->name_len, 0u, parent_node, 0u, 0u, d->modified);
        if (ix64 == UINT64_MAX || ix64 > 0xFFFFFFFDu) return BROOT_SKIP_NODE;
        uint32_t ix = (uint32_t)ix64;
        if (ix != s->dir_nodes || ix >= s->dir_count + 1u) return BROOT_SKIP_NODE;
        d->node_ix = ix;
        s->dir_nodes = ix + 1u;
        s->direct_children[parent_node] += 1u;
        parent_node = ix;
    }
    return s->dirs[idx].node_ix;
}

static int collect_dirs(uint64_t volume, MftDir** out_dirs, size_t* out_count, Arena* names) {
    uint8_t* batch = (uint8_t*)malloc(BROOT_MFT_BATCH);
    if (!batch) return 0;
    MftDir* dirs = NULL;
    size_t count = 0u, cap = 0u;
    const uint8_t root_name[1] = {'.'};
    int ok = dirs_add(&dirs, &count, &cap, names, 5u, 5u, 0u, root_name, 1u);
    NtfsHandle* progh = (NtfsHandle*)(uintptr_t)volume;
    if (progh) mft_progress_write(1u, progh->next_record, progh->total_records, 0u, 0u, 1);
    while (ok) {
        int32_t err = 0;
        int64_t got = bloodroot_ntfs_mft_next_filtered(volume, batch, BROOT_MFT_BATCH, &err, 1u);
        if (got < 0) { ok = 0; break; }
        if (got == 0) break;
        size_t used = (size_t)got, at = 0u;
        while (at + BROOT_MFT_HEADER <= used) {
            const uint8_t* e = batch + at;
            uint32_t nl = ntfs_rd16(e + 36u);
            if (at + BROOT_MFT_HEADER + nl > used) break;
            uint32_t record = ntfs_rd32(e);
            uint8_t kind = e[4], link = e[5];
            uint64_t modified = ntfs_rd64(e + 40u);
            if (kind == 1u && link == 0u && record >= 16u && record != 5u) {
                if (!dirs_add(&dirs, &count, &cap, names, record & BROOT_RECORD_MASK,
                              ntfs_rd64(e + 16u) & BROOT_RECORD_MASK, modified,
                              e + BROOT_MFT_HEADER, nl)) { ok = 0; break; }
            }
            at += BROOT_MFT_HEADER + nl;
        }
        if (progh) mft_progress_write(1u, progh->next_record, progh->total_records, 0u, 0u, 0);
    }
    free(batch);
    if (!ok) { free(dirs); return 0; }
    qsort(dirs, count, sizeof(MftDir), dir_record_cmp);
    int root_idx = find_dir(dirs, count, 5u);
    if (root_idx < 0) { free(dirs); return 0; }
    if (count > 0u && count < cap) {
        MftDir* shrunk = (MftDir*)realloc(dirs, count * sizeof(MftDir));
        if (shrunk) dirs = shrunk;
    }
    *out_dirs = dirs;
    *out_count = count;
    return 1;
}

// One raw $MFT read: collect directory entries and append compact file entries
// to the spill. Replaying the spill later replaces the second raw MFT pass.
static int collect_dirs_and_spill(uint64_t volume, MftDir** out_dirs, size_t* out_count,
                                  Arena* names, MftSpill* spill) {
    uint8_t* batch = (uint8_t*)malloc(BROOT_MFT_BATCH);
    if (!batch) return 0;
    MftDir* dirs = NULL;
    size_t count = 0u, cap = 0u;
    const uint8_t root_name[1] = {'.'};
    int ok = dirs_add(&dirs, &count, &cap, names, 5u, 5u, 0u, root_name, 1u);
    NtfsHandle* progh = (NtfsHandle*)(uintptr_t)volume;
    if (ok && progh) mft_progress_write(1u, progh->next_record, progh->total_records, 0u, 0u, 1);
    while (ok) {
        int32_t err = 0;
        int64_t got = bloodroot_ntfs_mft_next_filtered(volume, batch, BROOT_MFT_BATCH, &err, 3u);
        if (got < 0) { ok = 0; break; }
        if (got == 0) break;
        size_t used = (size_t)got, at = 0u;
        while (at + BROOT_MFT_HEADER <= used) {
            const uint8_t* e = batch + at;
            uint32_t nl = ntfs_rd16(e + 36u);
            if (at + BROOT_MFT_HEADER + nl > used) break;
            uint32_t record = ntfs_rd32(e);
            uint8_t kind = e[4], link = e[5];
            uint64_t modified = ntfs_rd64(e + 40u);
            if (kind == 1u) {
                if (link == 0u && record >= 16u && record != 5u) {
                    if (!dirs_add(&dirs, &count, &cap, names, record & BROOT_RECORD_MASK,
                                  ntfs_rd64(e + 16u) & BROOT_RECORD_MASK, modified,
                                  e + BROOT_MFT_HEADER, nl)) { ok = 0; break; }
                }
            } else if (kind == 0u && record >= 16u) {
                if (!spill_append(spill, e, BROOT_MFT_HEADER + (size_t)nl)) { ok = 0; break; }
            }
            at += BROOT_MFT_HEADER + nl;
        }
        if (progh) mft_progress_write(1u, progh->next_record, progh->total_records, 0u, 0u, 0);
    }
    free(batch);
    if (!ok || !spill_flush(spill)) { free(dirs); return 0; }
    qsort(dirs, count, sizeof(MftDir), dir_record_cmp);
    if (find_dir(dirs, count, 5u) < 0) { free(dirs); return 0; }
    if (count > 0u && count < cap) {
        MftDir* shrunk = (MftDir*)realloc(dirs, count * sizeof(MftDir));
        if (shrunk) dirs = shrunk;
    }
    *out_dirs = dirs;
    *out_count = count;
    return 1;
}

static int attach_file_entry(MftScan* s, const uint8_t* e, uint32_t nl) {
    uint64_t parent_rec = ntfs_rd64(e + 16u) & BROOT_RECORD_MASK;
    int pidx = find_dir_mapped(s, parent_rec);
    if (pidx < 0) return 1;
    uint32_t parent_ix = s->dirs[pidx].node_ix;
    if (parent_ix >= BROOT_SKIP_NODE || parent_ix >= s->dir_nodes) return 1;
    uint64_t size = e[5] == 0u ? ntfs_rd64(e + 24u) : 0u;
    uint64_t modified = ntfs_rd64(e + 40u);
    uint64_t ix64 = bloodroot_tree_writer_node(s->writer, e + BROOT_MFT_HEADER, nl,
        1u, parent_ix, size, 1u, modified);
    if (ix64 == UINT64_MAX || ix64 > 0xFFFFFFFDu) return 0;
    uint32_t ix = (uint32_t)ix64;
    uint64_t alloc = e[5] == 0u ? mft_alloc_bytes(size, s->cluster) : 0u;
    if (bloodroot_tree_writer_set_allocated(s->writer, ix, alloc) != 0) return 0;
    s->files += 1u;
    s->bytes += size;
    s->dir_size[parent_ix] += size;
    s->dir_alloc[parent_ix] += alloc;
    s->dir_items[parent_ix] += 1u;
    s->direct_children[parent_ix] += 1u;
    return 1;
}

// Replays compact file entries from the spill. Returns 0 on success, -1 when
// the spill itself could not be read back intact, or -2 on a writer failure.
static int emit_files_from_spill(MftScan* s, MftSpill* sp) {
    if (!spill_flush(sp)) return -1;
    LARGE_INTEGER zero;
    zero.QuadPart = 0;
    if (!SetFilePointerEx(sp->file, zero, NULL, FILE_BEGIN)) return -1;
    size_t cap = 512u * 1024u;
    size_t max_entry = BROOT_MFT_HEADER + BROOT_MAX_NAME;
    if (cap < max_entry * 2u) cap = max_entry * 2u;
    uint8_t* buf = (uint8_t*)malloc(cap);
    if (!buf) return -1;
    size_t have = 0u;
    uint64_t read_total = 0u;
    uint64_t total = sp->written > 0u ? sp->written : 1u;
    int result = 0;
    mft_progress_write(2u, 0u, total, s->files, s->bytes, 1);
    for (;;) {
        size_t room = cap - have;
        if (room == 0u) { result = -1; break; }
        DWORD got = 0u;
        if (!ReadFile(sp->file, buf + have, (DWORD)room, &got, NULL)) { result = -1; break; }
        if (got == 0u) break;
        have += (size_t)got;
        read_total += (uint64_t)got;
        size_t at = 0u;
        while (at + BROOT_MFT_HEADER <= have) {
            const uint8_t* e = buf + at;
            uint32_t nl = ntfs_rd16(e + 36u);
            if (at + BROOT_MFT_HEADER + nl > have) break;
            if (e[4] == 0u && ntfs_rd32(e) >= 16u) {
                if (!attach_file_entry(s, e, nl)) { result = -2; break; }
            }
            at += BROOT_MFT_HEADER + nl;
        }
        if (result != 0) break;
        if (at > 0u) {
            if (at < have) memmove(buf, buf + at, have - at);
            have -= at;
        }
        if (have > max_entry) { result = -1; break; }
        mft_progress_write(2u, read_total, total, s->files, s->bytes, 0);
    }
    if (result == 0 && (have != 0u || read_total != sp->written)) result = -1;
    free(buf);
    return result;
}

static int emit_files(MftScan* s, uint64_t volume, size_t* created_dirs) {
    uint8_t* batch = (uint8_t*)malloc(BROOT_MFT_BATCH);
    if (!batch) return 0;
    int ok = 1;
    NtfsHandle* progh = (NtfsHandle*)(uintptr_t)volume;
    for (;;) {
        int32_t err = 0;
        int64_t got = bloodroot_ntfs_mft_next_filtered(volume, batch, BROOT_MFT_BATCH, &err, 2u);
        if (got < 0) { ok = 0; break; }
        if (got == 0) break;
        size_t used = (size_t)got, at = 0u;
        while (at + BROOT_MFT_HEADER <= used) {
            const uint8_t* e = batch + at;
            uint32_t nl = ntfs_rd16(e + 36u);
            if (at + BROOT_MFT_HEADER + nl > used) break;
            uint8_t kind = e[4];
            uint32_t record = ntfs_rd32(e);
            if (kind == 0u && record >= 16u) {
                if (!attach_file_entry(s, e, nl)) { ok = 0; break; }
            }
            at += BROOT_MFT_HEADER + nl;
        }
        if (!ok) break;
        if (progh) mft_progress_write(2u, progh->next_record, progh->total_records, s->files, s->bytes, 0);
    }
    free(batch);
    (void)created_dirs;
    return ok;
}

static int kid_cmp(const void* left, const void* right) {
    const MftKid* a = (const MftKid*)left;
    const MftKid* b = (const MftKid*)right;
    if (a->size != b->size) return a->size < b->size ? 1 : -1;
    return (a->ix > b->ix) - (a->ix < b->ix);
}

int32_t bloodroot_ntfs_scan_tree(uint64_t writer, const uint16_t* root, size_t root_len,
                                 uint8_t* out, size_t out_cap) {
    if (!writer || !root || root_len < 2u || !out || out_cap < 32u) return -1;
    int32_t open_err = 0;
    uint64_t volume = bloodroot_ntfs_open(root, 2u, &open_err);
    if (!volume) return -1;
    int touched = 0;
    Arena names;
    memset(&names, 0, sizeof(names));
    MftDir* dirs = NULL;
    size_t dir_count = 0u;
    MftSpill spill;
    memset(&spill, 0, sizeof(spill));
    spill.file = INVALID_HANDLE_VALUE;
    int use_spill = 0;
    if (spill_open(&spill, writer)) {
        if (collect_dirs_and_spill(volume, &dirs, &dir_count, &names, &spill)) {
            use_spill = 1;
        } else {
            // The temp spill is only an optimization. If it cannot be created
            // or written before any tree node exists, restart with the proven
            // two-pass reader instead of falling back to a full Walk.
            spill_close(&spill);
            free(names.bytes);
            memset(&names, 0, sizeof(names));
            dirs = NULL;
            dir_count = 0u;
            bloodroot_ntfs_rewind(volume);
        }
    }
    if (!use_spill && !collect_dirs(volume, &dirs, &dir_count, &names)) {
        spill_close(&spill);
        bloodroot_ntfs_close(volume);
        free(names.bytes);
        return -1;
    }
    uint64_t target_record = 5u;
    if (!resolve_target_dir(dirs, dir_count, &names, root, root_len, &target_record)) {
        spill_close(&spill);
        bloodroot_ntfs_close(volume);
        free(names.bytes);
        free(dirs);
        return -1;
    }
    int target_idx = find_dir(dirs, dir_count, target_record);
    if (target_idx < 0) {
        spill_close(&spill);
        bloodroot_ntfs_close(volume);
        free(names.bytes);
        free(dirs);
        return -1;
    }
    dirs[target_idx].node_ix = 0u;
    // Keep the handle rewound for the raw fallback file pass; the single-pass
    // path replays its compact spill instead and never touches it again.
    bloodroot_ntfs_rewind(volume);
    MftScan s;
    memset(&s, 0, sizeof(s));
    s.writer = writer;
    s.dirs = dirs;
    s.dir_count = dir_count;
    s.names = &names;
    size_t slots = dir_count + 1u;
    s.dir_size = (uint64_t*)calloc(slots, sizeof(uint64_t));
    s.dir_items = (uint64_t*)calloc(slots, sizeof(uint64_t));
    s.dir_alloc = (uint64_t*)calloc(slots, sizeof(uint64_t));
    s.direct_children = (uint32_t*)calloc(slots, sizeof(uint32_t));
    uint32_t* child_starts = NULL;
    uint32_t* child_idx = NULL;
    uint64_t* child_sizes = NULL;
    uint64_t* kids = NULL;
    MftKid* pairs = NULL;
    if (!s.dir_size || !s.dir_items || !s.dir_alloc || !s.direct_children) { goto cleanup; }
    BloodrootNtfsInfo vinfo;
    memset(&vinfo, 0, sizeof(vinfo));
    s.cluster = (bloodroot_ntfs_info(volume, &vinfo) == 0 && vinfo.bytes_per_cluster >= 512u)
        ? vinfo.bytes_per_cluster : 4096u;
    if (!dir_map_build(&s)) goto cleanup;
    s.dir_nodes = 1u;
    for (size_t i = 0u; i < dir_count; i++) {
        uint32_t ix = ensure_dir_node(&s, i);
        if (ix >= BROOT_SKIP_NODE && s.dirs[i].node_ix != BROOT_SKIP_NODE) { goto cleanup; }
        if (ix < BROOT_SKIP_NODE) touched = 1;
    }
    if (!touched) { goto cleanup; }
    // Directory names are no longer needed once every directory node exists.
    free(names.bytes);
    names.bytes = NULL;
    names.len = 0u;
    names.cap = 0u;
    if (use_spill) {
        int emitted = emit_files_from_spill(&s, &spill);
        if (emitted == 0) {
            spill_close(&spill);
        } else if (emitted == -1 && s.files == 0u) {
            // The spill could not be replayed before any file was attached:
            // redo the raw MFT file pass rather than keeping a partial result.
            spill_close(&spill);
            bloodroot_ntfs_rewind(volume);
            if (!emit_files(&s, volume, NULL)) { goto cleanup; }
        } else {
            spill_close(&spill);
            goto cleanup;
        }
    } else if (!emit_files(&s, volume, NULL)) {
        goto cleanup;
    }
    bloodroot_ntfs_close(volume);
    volume = 0u;
    // File attachment is done; drop the lookup structures before building the
    // child lists so they do not overlap with the writer's node pages.
    free(s.dir_map);
    s.dir_map = NULL;
    free(dirs);
    dirs = NULL;
    mft_progress_write(3u, 1u, 1u, s.files, s.bytes, 1);
    // Aggregate subtree sizes bottom-up. Parent directories always have a
    // smaller writer node index than their children.
    for (uint32_t i = s.dir_nodes; i-- > 1u;) {
        uint32_t parent = UINT32_MAX;
        if (bloodroot_tree_writer_node_parent(s.writer, i, &parent) != 0) goto cleanup;
        if (parent < s.dir_nodes) {
            s.dir_size[parent] += s.dir_size[i];
            s.dir_items[parent] += s.dir_items[i];
            s.dir_alloc[parent] += s.dir_alloc[i];
        }
    }
    for (uint32_t i = 0u; i < s.dir_nodes; i++) {
        if (bloodroot_tree_writer_set_size_items(s.writer, i, s.dir_size[i], s.dir_items[i]) != 0) goto cleanup;
        if (bloodroot_tree_writer_set_allocated(s.writer, i, s.dir_alloc[i]) != 0) goto cleanup;
    }
    free(s.dir_alloc);
    s.dir_alloc = NULL;
    uint32_t total_nodes = bloodroot_tree_writer_node_count(s.writer);
    if (total_nodes < s.dir_nodes) goto cleanup;
    child_starts = (uint32_t*)calloc((size_t)s.dir_nodes + 1u, sizeof(uint32_t));
    if (!child_starts) goto cleanup;
    uint64_t total_children = 0u;
    for (uint32_t i = 0u; i < s.dir_nodes; i++) total_children += s.direct_children[i];
    if (total_children != (uint64_t)(total_nodes - 1u) || total_children > 0xFFFFFFFFULL) goto cleanup;
    if (total_children > 0u) {
        child_idx = (uint32_t*)malloc((size_t)total_children * sizeof(uint32_t));
        child_sizes = (uint64_t*)malloc((size_t)total_children * sizeof(uint64_t));
        if (!child_idx || !child_sizes) goto cleanup;
    }
    uint32_t run = 0u;
    for (uint32_t i = 0u; i < s.dir_nodes; i++) {
        child_starts[i] = run;
        uint32_t count_i = s.direct_children[i];
        s.direct_children[i] = run;
        run += count_i;
    }
    child_starts[s.dir_nodes] = run;
    if ((uint64_t)run != total_children) goto cleanup;
    for (uint32_t ix = 1u; ix < total_nodes; ix++) {
        uint32_t parent = UINT32_MAX;
        uint64_t size = 0u;
        if (bloodroot_tree_writer_node_info(s.writer, ix, &parent, &size) != 0 || parent >= s.dir_nodes) goto cleanup;
        uint32_t at = s.direct_children[parent]++;
        child_idx[at] = ix;
        child_sizes[at] = size;
    }
    free(s.direct_children);
    s.direct_children = NULL;
    size_t kids_cap = 0u;
    size_t pairs_cap = 0u;
    for (uint32_t i = 0u; i < s.dir_nodes; i++) {
        size_t count = (size_t)(child_starts[i + 1u] - child_starts[i]);
        if (count > kids_cap) {
            uint64_t* grown = (uint64_t*)realloc(kids, count * sizeof(uint64_t));
            if (!grown) goto cleanup;
            kids = grown;
            kids_cap = count;
        }
        if (count > pairs_cap) {
            MftKid* grown = (MftKid*)realloc(pairs, count * sizeof(MftKid));
            if (!grown) goto cleanup;
            pairs = grown;
            pairs_cap = count;
        }
        for (size_t j = 0u; j < count; j++) {
            size_t k = (size_t)child_starts[i] + j;
            pairs[j].size = child_sizes[k];
            pairs[j].ix = (uint64_t)child_idx[k];
        }
        if (count > 1u) qsort(pairs, count, sizeof(MftKid), kid_cmp);
        for (size_t j = 0u; j < count; j++) kids[j] = pairs[j].ix;
        if (bloodroot_tree_writer_finish_dir(s.writer, i, s.dir_size[i], s.dir_items[i], kids, count) != 0) goto cleanup;
    }
    free(kids);
    free(pairs);
    free(child_idx);
    free(child_sizes);
    free(child_starts);
    uint64_t stats[4] = { s.files, (uint64_t)(s.dir_nodes > 0u ? s.dir_nodes - 1u : 0u), s.dir_size[0], 0u };
    memcpy(out, stats, sizeof(stats));
    mft_progress_write(4u, 1u, 1u, s.files, s.bytes, 1);
    free(s.dir_size); free(s.dir_items);
    spill_close(&spill);
    free(dirs);
    free(names.bytes);
    return 0;

cleanup:
    if (volume) bloodroot_ntfs_close(volume);
    spill_close(&spill);
    free(child_starts);
    free(child_idx);
    free(child_sizes);
    free(kids);
    free(pairs);
    free(s.dir_map);
    free(s.direct_children);
    free(s.dir_size); free(s.dir_items); free(s.dir_alloc);
    free(dirs);
    free(names.bytes);
    return touched ? -2 : -1;
}
