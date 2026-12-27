// tree_store.c - compact disk-backed scan trees for Bloodroot.
//
// The scanner streams fixed node records, child edges and UTF-8 names into
// temporary files. Finishing assembles one v3 snapshot with slack capacity,
// then maps it copy-on-write so table mutations stay private to the session.
// v1/v2 saved scans are streamed through the same writer once on load.

#include <windows.h>
#include <winioctl.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define BR_TREE_MAGIC 0x33545242u
#define BR_V2_MAGIC 0x31535242u
#define BR_TREE_VERSION 3u
#define BR_MAX_NODES 80000000ULL
#define BR_NODE_SLACK 1024ULL
#define BR_EDGE_SLACK 16384ULL
#define BR_NAME_SLACK 65536ULL
#define BR_WRITER_MAGIC 0x57525442u
#define BR_HANDLE_MAGIC 0x48525442u
#define BR_SEEN_MAGIC 0x53525442u
#define BR_IO_BUF (256u * 1024u)
// Node views are mapped in small windows. The full sparse node file is 4.48 GB
// at its maximum, and mapping all of it made every written node page count
// against the process working set during scans.
#define BR_NODE_WINDOW_NODES 65536u
#define BR_NODE_WINDOW_SLOTS 4u

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t header_size;
    uint32_t flags;
    uint64_t node_count;
    uint64_t node_cap;
    uint64_t edge_count;
    uint64_t edge_cap;
    uint64_t names_len;
    uint64_t names_cap;
    uint64_t nodes_off;
    uint64_t edges_off;
    uint64_t names_off;
    uint64_t bad_off;
    uint64_t bad_count;
    uint32_t root_off;
    uint32_t root_len;
    uint32_t resolved_off;
    uint32_t resolved_len;
    uint32_t root_path_off;
    uint32_t root_path_len;
    uint64_t saved_at;
    uint64_t elapsed;
    uint64_t errors;
    uint64_t cloud_only;
    uint8_t pad[96];
} BrHeader;

typedef struct {
    uint64_t name_off;
    uint32_t name_len;
    uint32_t parent;       // UINT32_MAX = none
    uint64_t size;
    uint64_t items;
    uint64_t modified;
    uint32_t child_start;
    uint32_t child_count;
    uint16_t kind;         // 0 dir, 1 file, 2 other
    uint16_t flags;
    uint32_t reserved;
} BrNode;

typedef struct {
    uint64_t path_off;
    uint32_t path_len;
    uint32_t whole;
    uint64_t errors;
} BrBad;
#pragma pack(pop)

_Static_assert(sizeof(BrHeader) == 256u, "v3 header must be 256 bytes");
_Static_assert(sizeof(BrNode) == 56u, "v3 node must be 56 bytes");
_Static_assert(sizeof(BrBad) == 24u, "v3 unreadable record must be 24 bytes");

typedef struct {
    uint64_t size;
    uint64_t items;
    uint64_t modified;
    int64_t parent;
    uint32_t kind;
    uint32_t child_count;
    uint32_t name_len;
    uint32_t pad;
} BrMeta;

typedef struct {
    uint64_t path_len;
    uint64_t errors;
    uint32_t whole;
    uint32_t pad;
} BrBadMeta;

typedef struct {
    HANDLE h;
    uint8_t* buf;
    size_t len;
    int failed;
} BrOut;

typedef struct {
    uint32_t win;
    int used;
    uint8_t* ptr;
    uint64_t stamp;
} BrNodeWindow;

typedef struct {
    uint32_t magic;
    wchar_t* final_path;
    int ephemeral;
    wchar_t* node_path;
    wchar_t* edge_path;
    wchar_t* name_path;
    wchar_t* final_tmp_path;
    HANDLE node_file;
    HANDLE node_map;
    BrNodeWindow windows[BR_NODE_WINDOW_SLOTS];
    uint32_t last_window;
    uint64_t window_clock;
    uint64_t node_count;
    BrOut names;
    BrOut edges;
    uint64_t names_len;
    uint64_t edge_count;
    BrBad* bads;
    uint32_t bad_count;
    uint32_t bad_cap;
    int failed;
} BrWriter;

typedef struct {
    uint32_t magic;
    HANDLE file;
    HANDLE map;
    uint8_t* base;
    size_t size;
    BrHeader header;
    BrNode* nodes;
    uint32_t* edges;
    uint8_t* names;
    BrBad* bads;
    int writable;
    int can_write;
    int delete_on_close;
} BrTree;

typedef struct {
    uint32_t magic;
    int ntfs;
    uint64_t*** top;
    uint64_t* fallback;
    size_t cap;
    size_t count;
} BrSeen;

static volatile LONG br_seq = 0;

static wchar_t* br_dup_wide(const uint16_t* p, size_t n) {
    wchar_t* out = (wchar_t*)malloc((n + 1u) * sizeof(wchar_t));
    if (!out) return NULL;
    for (size_t i = 0; i < n; i++) out[i] = (wchar_t)p[i];
    out[n] = 0;
    return out;
}

static wchar_t* br_join_suffix(const wchar_t* base, const wchar_t* suffix) {
    size_t a = wcslen(base), b = wcslen(suffix);
    wchar_t* out = (wchar_t*)malloc((a + b + 1u) * sizeof(wchar_t));
    if (!out) return NULL;
    memcpy(out, base, a * sizeof(wchar_t));
    memcpy(out + a, suffix, (b + 1u) * sizeof(wchar_t));
    return out;
}

static DWORD br_errno(int negative) { return (DWORD)(-(int)negative); }

static int br_out_init(BrOut* o, HANDLE h) {
    memset(o, 0, sizeof(*o));
    o->h = h;
    o->buf = (uint8_t*)malloc(BR_IO_BUF);
    if (!o->buf) { o->failed = 1; return 0; }
    return 1;
}

static int br_out_flush(BrOut* o) {
    size_t at = 0;
    while (at < o->len) {
        DWORD wrote = 0;
        DWORD want = (DWORD)((o->len - at) > 0x7fffffffu ? 0x7fffffffu : (o->len - at));
        if (!WriteFile(o->h, o->buf + at, want, &wrote, NULL) || wrote == 0u) {
            o->failed = 1;
            return 0;
        }
        at += (size_t)wrote;
    }
    o->len = 0;
    return 1;
}

static int br_out_write(BrOut* o, const uint8_t* data, size_t len) {
    if (o->failed) return 0;
    while (len > 0u) {
        size_t space = BR_IO_BUF - o->len;
        size_t take = len < space ? len : space;
        memcpy(o->buf + o->len, data, take);
        o->len += take;
        data += take;
        len -= take;
        if (o->len == BR_IO_BUF && !br_out_flush(o)) return 0;
    }
    return 1;
}

static int br_out_append(BrOut* o, const void* data, size_t len) {
    return br_out_write(o, (const uint8_t*)data, len);
}

static void br_out_release(BrOut* o) {
    if (o->buf) free(o->buf);
    o->buf = NULL;
    o->len = 0;
    if (o->h && o->h != INVALID_HANDLE_VALUE) CloseHandle(o->h);
    o->h = INVALID_HANDLE_VALUE;
}

static HANDLE br_create_temp(const wchar_t* path) {
    return CreateFileW(path, GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, NULL);
}

static int br_copy_file_contents(HANDLE src, uint64_t bytes, HANDLE dst, uint8_t* buf, size_t cap) {
    LARGE_INTEGER zero;
    zero.QuadPart = 0;
    if (!SetFilePointerEx(src, zero, NULL, FILE_BEGIN)) return 0;
    uint64_t left = bytes;
    while (left > 0u) {
        DWORD want = (DWORD)(left > cap ? cap : left);
        DWORD got = 0;
        if (!ReadFile(src, buf, want, &got, NULL) || got == 0u) return 0;
        DWORD put = 0;
        while (put < got) {
            DWORD wrote = 0;
            if (!WriteFile(dst, buf + put, got - put, &wrote, NULL) || wrote == 0u) return 0;
            put += wrote;
        }
        left -= got;
    }
    return 1;
}

static int br_write_zeros(HANDLE dst, uint64_t bytes, uint8_t* zeros, size_t cap) {
    memset(zeros, 0, cap);
    while (bytes > 0u) {
        DWORD want = (DWORD)(bytes > cap ? cap : bytes);
        DWORD wrote = 0;
        if (!WriteFile(dst, zeros, want, &wrote, NULL) || wrote == 0u) return 0;
        bytes -= wrote;
    }
    return 1;
}

static BrWriter* br_writer_create(const wchar_t* final_path, int ephemeral) {
    BrWriter* w = (BrWriter*)calloc(1u, sizeof(BrWriter));
    if (!w) return NULL;
    w->magic = BR_WRITER_MAGIC;
    w->ephemeral = ephemeral;
    w->final_path = _wcsdup(final_path);
    if (!w->final_path) { free(w); return NULL; }
    LONG seq = InterlockedIncrement(&br_seq);
    wchar_t suffix[200];
    swprintf(suffix, 200u, L".%lu.%ld", (unsigned long)GetCurrentProcessId(), (long)seq);
    w->node_path = br_join_suffix(final_path, L".nodes");
    w->edge_path = br_join_suffix(final_path, L".edges");
    w->name_path = br_join_suffix(final_path, L".names");
    w->final_tmp_path = _wcsdup(w->final_path);
    if (!w->node_path || !w->edge_path || !w->name_path || !w->final_tmp_path) {
        free(w->final_path); free(w->node_path); free(w->edge_path); free(w->name_path); free(w->final_tmp_path);
        free(w); return NULL;
    }
    // Put the unique tag before each auxiliary suffix so parallel scans never collide.
    size_t fl = wcslen(final_path), sl = wcslen(suffix);
    wchar_t* base = malloc((fl + sl + 1u) * sizeof(wchar_t));
    if (!base) { free(w->final_path); free(w->node_path); free(w->edge_path); free(w->name_path); free(w->final_tmp_path); free(w); return NULL; }
    memcpy(base, final_path, fl * sizeof(wchar_t));
    memcpy(base + fl, suffix, (sl + 1u) * sizeof(wchar_t));
    free(w->node_path); free(w->edge_path); free(w->name_path); free(w->final_tmp_path);
    w->node_path = br_join_suffix(base, L".nodes");
    w->edge_path = br_join_suffix(base, L".edges");
    w->name_path = br_join_suffix(base, L".names");
    w->final_tmp_path = br_join_suffix(base, L".final");
    free(base);
    if (!w->node_path || !w->edge_path || !w->name_path || !w->final_tmp_path) {
        free(w->final_path); free(w->node_path); free(w->edge_path); free(w->name_path); free(w->final_tmp_path); free(w); return NULL;
    }
    w->node_file = br_create_temp(w->node_path);
    if (w->node_file == INVALID_HANDLE_VALUE) { w->node_file = NULL; free(w->final_path); free(w->node_path); free(w->edge_path); free(w->name_path); free(w->final_tmp_path); free(w); return NULL; }
    HANDLE eh = br_create_temp(w->edge_path);
    HANDLE nh = br_create_temp(w->name_path);
    if (eh == INVALID_HANDLE_VALUE || nh == INVALID_HANDLE_VALUE) {
        if (eh != INVALID_HANDLE_VALUE) CloseHandle(eh);
        if (nh != INVALID_HANDLE_VALUE) CloseHandle(nh);
        CloseHandle(w->node_file); DeleteFileW(w->node_path); DeleteFileW(w->edge_path); DeleteFileW(w->name_path);
        free(w->final_path); free(w->node_path); free(w->edge_path); free(w->name_path); free(w->final_tmp_path); free(w); return NULL;
    }
    if (!br_out_init(&w->edges, eh) || !br_out_init(&w->names, nh)) {
        br_out_release(&w->edges); br_out_release(&w->names); CloseHandle(w->node_file);
        DeleteFileW(w->node_path); DeleteFileW(w->edge_path); DeleteFileW(w->name_path);
        free(w->final_path); free(w->node_path); free(w->edge_path); free(w->name_path); free(w->final_tmp_path); free(w); return NULL;
    }
    // Sparse max-size node table: only records actually written consume disk.
    DWORD ignored = 0;
    DeviceIoControl(w->node_file, FSCTL_SET_SPARSE, NULL, 0u, NULL, 0u, &ignored, NULL);
    LARGE_INTEGER maxlen;
    maxlen.QuadPart = (LONGLONG)(BR_MAX_NODES * sizeof(BrNode));
    if (!SetFilePointerEx(w->node_file, maxlen, NULL, FILE_BEGIN) || !SetEndOfFile(w->node_file)) {
        br_out_release(&w->edges); br_out_release(&w->names); CloseHandle(w->node_file);
        DeleteFileW(w->node_path); DeleteFileW(w->edge_path); DeleteFileW(w->name_path);
        free(w->final_path); free(w->node_path); free(w->edge_path); free(w->name_path); free(w->final_tmp_path); free(w); return NULL;
    }
    w->node_map = CreateFileMappingW(w->node_file, NULL, PAGE_READWRITE, 0u, 0u, NULL);
    if (!w->node_map) { goto fail_node; }
    return w;
fail_node:
    if (w->node_map) CloseHandle(w->node_map);
    if (w->node_file) { CloseHandle(w->node_file); DeleteFileW(w->node_path); }
    br_out_release(&w->edges); br_out_release(&w->names);
    DeleteFileW(w->edge_path); DeleteFileW(w->name_path);
    free(w->final_path); free(w->node_path); free(w->edge_path); free(w->name_path); free(w->final_tmp_path); free(w);
    return NULL;
}

static void br_writer_unmap_windows(BrWriter* w) {
    if (!w) return;
    for (uint32_t i = 0u; i < BR_NODE_WINDOW_SLOTS; i++) {
        if (w->windows[i].ptr) UnmapViewOfFile(w->windows[i].ptr);
        w->windows[i].ptr = NULL;
        w->windows[i].used = 0;
    }
    w->last_window = 0u;
}

static BrNode* br_writer_node_window(BrWriter* w, uint64_t ix) {
    if (!w || w->magic != BR_WRITER_MAGIC || !w->node_map || ix >= BR_MAX_NODES) return NULL;
    uint64_t win = ix / (uint64_t)BR_NODE_WINDOW_NODES;
    uint32_t slot = (uint32_t)(ix % (uint64_t)BR_NODE_WINDOW_NODES);
    uint32_t last = w->last_window;
    if (last < BR_NODE_WINDOW_SLOTS && w->windows[last].used && (uint64_t)w->windows[last].win == win) {
        w->windows[last].stamp = ++w->window_clock;
        return (BrNode*)(w->windows[last].ptr + (uint64_t)slot * sizeof(BrNode));
    }
    BrNodeWindow* hit = NULL;
    BrNodeWindow* free_slot = NULL;
    for (uint32_t i = 0u; i < BR_NODE_WINDOW_SLOTS; i++) {
        BrNodeWindow* c = &w->windows[i];
        if (c->used && (uint64_t)c->win == win) { hit = c; w->last_window = i; break; }
        if (!c->used && !free_slot) free_slot = c;
    }
    if (hit) {
        hit->stamp = ++w->window_clock;
        return (BrNode*)(hit->ptr + (uint64_t)slot * sizeof(BrNode));
    }
    BrNodeWindow* dst = free_slot;
    if (!dst) {
        dst = &w->windows[0];
        for (uint32_t i = 1u; i < BR_NODE_WINDOW_SLOTS; i++) {
            if (w->windows[i].stamp < dst->stamp) dst = &w->windows[i];
        }
        if (dst->ptr) UnmapViewOfFile(dst->ptr);
        dst->ptr = NULL;
        dst->used = 0;
    }
    uint64_t first = win * (uint64_t)BR_NODE_WINDOW_NODES;
    uint64_t left = BR_MAX_NODES - first;
    uint64_t count = left < (uint64_t)BR_NODE_WINDOW_NODES ? left : (uint64_t)BR_NODE_WINDOW_NODES;
    uint64_t offset = first * sizeof(BrNode);
    SIZE_T length = (SIZE_T)(count * sizeof(BrNode));
    uint8_t* p = (uint8_t*)MapViewOfFile(w->node_map, FILE_MAP_ALL_ACCESS,
        (DWORD)(offset >> 32u), (DWORD)(offset & 0xffffffffULL), length);
    if (!p) return NULL;
    dst->win = (uint32_t)win;
    dst->used = 1;
    dst->ptr = p;
    dst->stamp = ++w->window_clock;
    w->last_window = (uint32_t)(dst - &w->windows[0]);
    return (BrNode*)(p + (uint64_t)slot * sizeof(BrNode));
}

static void br_writer_dispose(BrWriter* w) {
    if (!w) return;
    br_writer_unmap_windows(w);
    if (w->node_map) CloseHandle(w->node_map);
    if (w->node_file) { CloseHandle(w->node_file); DeleteFileW(w->node_path); }
    br_out_release(&w->edges);
    br_out_release(&w->names);
    if (w->edge_path) DeleteFileW(w->edge_path);
    if (w->name_path) DeleteFileW(w->name_path);
    free(w->final_path); free(w->node_path); free(w->edge_path); free(w->name_path); free(w->final_tmp_path);
    free(w->bads);
    w->magic = 0u;
    free(w);
}

static int br_writer_append_name(BrWriter* w, const uint8_t* name, size_t len, uint64_t* off) {
    if (w->names_len > 0xffffffffULL - (uint64_t)len) { w->failed = 1; return 0; }
    if (off) *off = w->names_len;
    if (!br_out_write(&w->names, name, len)) { w->failed = 1; return 0; }
    w->names_len += (uint64_t)len;
    return 1;
}

static int br_writer_node(BrWriter* w, const uint8_t* name, size_t name_len,
    uint32_t kind, uint32_t parent, uint64_t size, uint64_t items, uint64_t modified, uint64_t* out_ix) {
    if (!w || w->magic != BR_WRITER_MAGIC || w->failed || kind > 2u) return 0;
    if (w->node_count >= BR_MAX_NODES || w->node_count > 0xfffffff0ULL) { w->failed = 1; return 0; }
    if (name_len > 0xffffffffULL) { w->failed = 1; return 0; }
    if (parent != 0xffffffffu && (uint64_t)parent >= w->node_count) { w->failed = 1; return 0; }
    uint64_t noff = 0u;
    if (!br_writer_append_name(w, name, name_len, &noff)) return 0;
    BrNode n;
    memset(&n, 0, sizeof(n));
    n.name_off = noff; n.name_len = (uint32_t)name_len; n.parent = parent;
    n.size = size; n.items = items; n.modified = modified; n.kind = (uint16_t)kind;
    BrNode* dst = br_writer_node_window(w, w->node_count);
    if (!dst) { w->failed = 1; return 0; }
    memcpy(dst, &n, sizeof(BrNode));
    *out_ix = w->node_count;
    w->node_count += 1u;
    return 1;
}

static int br_writer_children_u64(BrWriter* w, uint32_t ix, const uint64_t* kids, size_t count) {
    if (!w || w->magic != BR_WRITER_MAGIC || w->failed || (uint64_t)ix >= w->node_count) return 0;
    if ((uint64_t)count > 0xffffffffULL || w->edge_count > 0xffffffffULL - (uint64_t)count) { w->failed = 1; return 0; }
    BrNode* n = br_writer_node_window(w, (uint64_t)ix);
    if (!n) { w->failed = 1; return 0; }
    n->child_start = (uint32_t)w->edge_count;
    n->child_count = (uint32_t)count;
    uint32_t chunk[4096];
    size_t at = 0u;
    while (at < count) {
        size_t take = count - at;
        if (take > 4096u) take = 4096u;
        for (size_t i = 0; i < take; i++) {
            uint64_t c = kids[at + i];
            if (c >= w->node_count || c > 0xffffffffULL) { w->failed = 1; return 0; }
            chunk[i] = (uint32_t)c;
        }
        if (!br_out_write(&w->edges, (const uint8_t*)chunk, take * sizeof(uint32_t))) { w->failed = 1; return 0; }
        at += take;
    }
    w->edge_count += (uint64_t)count;
    return 1;
}

static int br_writer_children_u64_source(BrWriter* w, uint32_t ix, const uint8_t* raw, size_t count, uint64_t node_count) {
    if (!w || w->magic != BR_WRITER_MAGIC || w->failed || (uint64_t)ix >= w->node_count) return 0;
    if ((uint64_t)count > 0xffffffffULL || w->edge_count > 0xffffffffULL - (uint64_t)count) return 0;
    BrNode* n = br_writer_node_window(w, (uint64_t)ix);
    if (!n) { w->failed = 1; return 0; }
    n->child_start = (uint32_t)w->edge_count;
    n->child_count = (uint32_t)count;
    uint32_t chunk[4096];
    size_t at = 0u;
    while (at < count) {
        size_t take = count - at;
        if (take > 4096u) take = 4096u;
        for (size_t i = 0; i < take; i++) {
            uint64_t c = 0u;
            memcpy(&c, raw + (at + i) * 8u, 8u);
            if (c >= node_count || c > 0xffffffffULL) return 0;
            chunk[i] = (uint32_t)c;
        }
        if (!br_out_write(&w->edges, (const uint8_t*)chunk, take * sizeof(uint32_t))) return 0;
        at += take;
    }
    w->edge_count += (uint64_t)count;
    return 1;
}

static int br_writer_finish_dir(BrWriter* w, uint32_t ix, uint64_t size, uint64_t items,
    const uint64_t* kids, size_t count) {
    if (!w || w->magic != BR_WRITER_MAGIC || w->failed || (uint64_t)ix >= w->node_count) return 0;
    BrNode* n = br_writer_node_window(w, (uint64_t)ix);
    if (!n) return 0;
    n->size = size;
    n->items = items;
    return br_writer_children_u64(w, ix, kids, count);
}

static int br_writer_add_bad(BrWriter* w, const uint8_t* path, size_t len, uint32_t whole, uint64_t errors) {
    if (!w || w->magic != BR_WRITER_MAGIC || w->failed) return 0;
    if (w->bad_count == 0xffffffffu) { w->failed = 1; return 0; }
    uint64_t off = 0u;
    if (!br_writer_append_name(w, path, len, &off)) return 0;
    if (w->bad_count == w->bad_cap) {
        uint32_t next = w->bad_cap == 0u ? 64u : w->bad_cap * 2u;
        if (next < w->bad_cap) { w->failed = 1; return 0; }
        BrBad* grown = (BrBad*)realloc(w->bads, (size_t)next * sizeof(BrBad));
        if (!grown) { w->failed = 1; return 0; }
        w->bads = grown; w->bad_cap = next;
    }
    w->bads[w->bad_count].path_off = off;
    w->bads[w->bad_count].path_len = (uint32_t)len;
    w->bads[w->bad_count].whole = whole;
    w->bads[w->bad_count].errors = errors;
    w->bad_count += 1u;
    return 1;
}

static wchar_t* br_writer_emit_final(BrWriter* w, const uint8_t* root, size_t root_len,
    const uint8_t* resolved, size_t resolved_len, const uint8_t* root_path, size_t root_path_len,
    uint64_t saved_at, uint64_t elapsed, uint64_t errors, uint64_t cloud_only) {
    if (!w || w->magic != BR_WRITER_MAGIC || w->failed || w->node_count == 0u) { br_writer_dispose(w); return NULL; }
    if (root_len > 0xffffffffULL || resolved_len > 0xffffffffULL || root_path_len > 0xffffffffULL) { br_writer_dispose(w); return NULL; }
    uint64_t ro = 0u, rso = 0u, rpo = 0u;
    if (!br_writer_append_name(w, root, root_len, &ro) ||
        !br_writer_append_name(w, resolved, resolved_len, &rso) ||
        !br_writer_append_name(w, root_path, root_path_len, &rpo)) { br_writer_dispose(w); return NULL; }
    if (!br_out_flush(&w->names) || !br_out_flush(&w->edges)) { br_writer_dispose(w); return NULL; }
    uint64_t node_cap = w->node_count + BR_NODE_SLACK;
    if (node_cap > BR_MAX_NODES) node_cap = BR_MAX_NODES;
    uint64_t edge_cap = w->edge_count + BR_EDGE_SLACK;
    if (edge_cap > 0xffffffffULL) edge_cap = 0xffffffffULL;
    uint64_t names_cap = w->names_len + BR_NAME_SLACK;
    if (names_cap > 0xffffffffULL) { br_writer_dispose(w); return NULL; }
    BrHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic = BR_TREE_MAGIC; hdr.version = BR_TREE_VERSION; hdr.header_size = sizeof(BrHeader);
    hdr.node_count = w->node_count; hdr.node_cap = node_cap;
    hdr.edge_count = w->edge_count; hdr.edge_cap = edge_cap;
    hdr.names_len = w->names_len; hdr.names_cap = names_cap;
    hdr.nodes_off = sizeof(BrHeader);
    hdr.edges_off = hdr.nodes_off + node_cap * sizeof(BrNode);
    hdr.names_off = hdr.edges_off + edge_cap * sizeof(uint32_t);
    hdr.bad_off = hdr.names_off + names_cap;
    hdr.bad_count = w->bad_count;
    hdr.root_off = (uint32_t)ro; hdr.root_len = (uint32_t)root_len;
    hdr.resolved_off = (uint32_t)rso; hdr.resolved_len = (uint32_t)resolved_len;
    hdr.root_path_off = (uint32_t)rpo; hdr.root_path_len = (uint32_t)root_path_len;
    hdr.saved_at = saved_at; hdr.elapsed = elapsed; hdr.errors = errors; hdr.cloud_only = cloud_only;
    HANDLE out = CreateFileW(w->final_tmp_path, GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (out == INVALID_HANDLE_VALUE) { br_writer_dispose(w); return NULL; }
    uint8_t* io = (uint8_t*)malloc(BR_IO_BUF);
    int ok = io != NULL;
    DWORD wrote = 0;
    if (ok && (!WriteFile(out, &hdr, sizeof(hdr), &wrote, NULL) || wrote != sizeof(hdr))) ok = 0;
    // Stream nodes through the bounded mapping windows instead of keeping the
    // whole sparse temp table resident in the process working set.
    if (ok) {
        uint64_t first = 0u;
        while (first < w->node_count) {
            BrNode* base = br_writer_node_window(w, first);
            if (!base) { ok = 0; break; }
            uint64_t in_window = (uint64_t)BR_NODE_WINDOW_NODES - (first % (uint64_t)BR_NODE_WINDOW_NODES);
            uint64_t count = w->node_count - first;
            if (count > in_window) count = in_window;
            uint64_t bytes = count * sizeof(BrNode);
            uint64_t at = 0u;
            while (at < bytes) {
                DWORD take = (DWORD)((bytes - at) > 0x7fffffffu ? 0x7fffffffu : (bytes - at));
                if (!WriteFile(out, (const uint8_t*)base + at, take, &wrote, NULL) || wrote != take) { ok = 0; break; }
                at += wrote;
            }
            if (!ok) break;
            first += count;
        }
    }
    if (ok) ok = br_write_zeros(out, (node_cap - w->node_count) * sizeof(BrNode), io, BR_IO_BUF);
    if (ok) ok = br_copy_file_contents(w->edges.h, w->edge_count * sizeof(uint32_t), out, io, BR_IO_BUF);
    if (ok) ok = br_write_zeros(out, (edge_cap - w->edge_count) * sizeof(uint32_t), io, BR_IO_BUF);
    if (ok) ok = br_copy_file_contents(w->names.h, w->names_len, out, io, BR_IO_BUF);
    if (ok) ok = br_write_zeros(out, names_cap - w->names_len, io, BR_IO_BUF);
    if (ok && w->bad_count > 0u) {
        if (!WriteFile(out, w->bads, w->bad_count * sizeof(BrBad), &wrote, NULL) || wrote != w->bad_count * sizeof(BrBad)) ok = 0;
    }
    if (ok && !FlushFileBuffers(out)) ok = 0;
    if (io) free(io);
    CloseHandle(out);
    wchar_t* temp = ok ? _wcsdup(w->final_tmp_path) : NULL;
    if (!ok) DeleteFileW(w->final_tmp_path);
    br_writer_dispose(w);
    return temp;
}

static BrTree* br_tree_open_path(const wchar_t* path, int delete_on_close) {
    HANDLE f = CreateFileW(path, GENERIC_READ | GENERIC_WRITE | (delete_on_close ? DELETE : 0u),
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
        delete_on_close ? FILE_FLAG_DELETE_ON_CLOSE : FILE_ATTRIBUTE_NORMAL, NULL);
    int can_write = 1;
    if (f == INVALID_HANDLE_VALUE) {
        f = CreateFileW(path, GENERIC_READ | (delete_on_close ? DELETE : 0u), FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        can_write = 0;
        if (f == INVALID_HANDLE_VALUE) return NULL;
    }
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(f, &sz) || sz.QuadPart < (LONGLONG)sizeof(BrHeader)) { CloseHandle(f); return NULL; }
    size_t size = (size_t)sz.QuadPart;
    // Keep the steady-state view read-only so the file pages are shared and
    // do not count as private committed memory. Mutations remap copy-on-write.
    HANDLE m = CreateFileMappingW(f, NULL, PAGE_READONLY, 0u, 0u, NULL);
    if (!m) { CloseHandle(f); return NULL; }
    uint8_t* base = (uint8_t*)MapViewOfFile(m, FILE_MAP_READ, 0u, 0u, size);
    if (!base) { CloseHandle(m); CloseHandle(f); return NULL; }
    BrHeader h;
    memcpy(&h, base, sizeof(h));
    int ok = h.magic == BR_TREE_MAGIC && h.version == BR_TREE_VERSION && h.header_size == sizeof(BrHeader) &&
        h.node_count > 0u && h.node_count <= BR_MAX_NODES && h.node_cap >= h.node_count && h.node_cap <= BR_MAX_NODES &&
        h.edge_cap >= h.edge_count && h.edge_cap <= 0xffffffffULL && h.names_cap >= h.names_len &&
        h.nodes_off == sizeof(BrHeader) && h.edges_off == h.nodes_off + h.node_cap * sizeof(BrNode) &&
        h.names_off == h.edges_off + h.edge_cap * sizeof(uint32_t) && h.bad_off == h.names_off + h.names_cap &&
        h.root_off <= h.names_len && (uint64_t)h.root_len <= h.names_len - h.root_off &&
        h.resolved_off <= h.names_len && (uint64_t)h.resolved_len <= h.names_len - h.resolved_off &&
        h.root_path_off <= h.names_len && (uint64_t)h.root_path_len <= h.names_len - h.root_path_off &&
        h.edges_off <= size && h.names_off <= size && h.bad_off <= size &&
        h.bad_count <= (size - h.bad_off) / sizeof(BrBad) && h.bad_off + h.bad_count * sizeof(BrBad) == size;
    if (!ok) { UnmapViewOfFile(base); CloseHandle(m); CloseHandle(f); return NULL; }
    BrTree* t = (BrTree*)calloc(1u, sizeof(BrTree));
    if (!t) { UnmapViewOfFile(base); CloseHandle(m); CloseHandle(f); return NULL; }
    t->magic = BR_HANDLE_MAGIC; t->file = f; t->map = m; t->base = base; t->size = size;
    t->header = h; t->writable = 0; t->can_write = can_write; t->delete_on_close = delete_on_close;
    t->nodes = (BrNode*)(base + h.nodes_off);
    t->edges = (uint32_t*)(base + h.edges_off);
    t->names = base + h.names_off;
    t->bads = (BrBad*)(base + h.bad_off);
    return t;
}

static int br_tree_ensure_writable(BrTree* t) {
    if (t->writable) return 1;
    if (!t->can_write) return 0;
    HANDLE wm = CreateFileMappingW(t->file, NULL, PAGE_WRITECOPY, 0u, 0u, NULL);
    if (!wm) return 0;
    uint8_t* wb = (uint8_t*)MapViewOfFile(wm, FILE_MAP_COPY, 0u, 0u, t->size);
    if (!wb) { CloseHandle(wm); return 0; }
    UnmapViewOfFile(t->base);
    CloseHandle(t->map);
    t->map = wm;
    t->base = wb;
    t->writable = 1;
    t->nodes = (BrNode*)(t->base + t->header.nodes_off);
    t->edges = (uint32_t*)(t->base + t->header.edges_off);
    t->names = t->base + t->header.names_off;
    t->bads = (BrBad*)(t->base + t->header.bad_off);
    return 1;
}

static void br_tree_close_internal(BrTree* t) {
    if (!t) return;
    if (t->base) UnmapViewOfFile(t->base);
    if (t->map) CloseHandle(t->map);
    if (t->file && t->file != INVALID_HANDLE_VALUE) CloseHandle(t->file);
    t->magic = 0u;
    free(t);
}

typedef struct { const uint8_t* p; size_t n; size_t at; } BrRead;

static int br_rd_bytes(BrRead* r, void* out, size_t n) {
    if (n > r->n - r->at) return 0;
    if (out) memcpy(out, r->p + r->at, n);
    r->at += n;
    return 1;
}

static int br_rd_u32(BrRead* r, uint32_t* v) {
    uint8_t b[4];
    if (!br_rd_bytes(r, b, 4u)) return 0;
    *v = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
    return 1;
}

static int br_rd_u64(BrRead* r, uint64_t* v) {
    uint8_t b[8];
    if (!br_rd_bytes(r, b, 8u)) return 0;
    uint64_t x = 0u;
    for (int i = 7; i >= 0; i--) x = (x << 8) | b[i];
    *v = x;
    return 1;
}

static int br_rd_u8(BrRead* r, uint8_t* v) {
    if (r->at >= r->n) return 0;
    *v = r->p[r->at++];
    return 1;
}

static int br_rd_text(BrRead* r, const uint8_t** data, uint32_t* len) {
    uint32_t n = 0u;
    if (!br_rd_u32(r, &n) || (size_t)n > r->n - r->at) return 0;
    *data = r->p + r->at;
    *len = n;
    r->at += (size_t)n;
    return 1;
}

static wchar_t* br_normalize_root(const wchar_t* in) {
    size_t n = wcslen(in);
    wchar_t* out = (wchar_t*)malloc((n + 2u) * sizeof(wchar_t));
    if (!out) return NULL;
    for (size_t i = 0; i < n; i++) out[i] = in[i] == L'/' ? L'\\' : in[i];
    out[n] = 0;
    if (n == 2u && out[1] == L':') { out[2] = L'\\'; out[3] = 0; }
    return out;
}

static int br_is_ntfs_root(const uint16_t* root, size_t len) {
    if (!root || len == 0u) return 0;
    wchar_t* w = br_dup_wide(root, len);
    if (!w) return 0;
    wchar_t* norm = br_normalize_root(w);
    free(w);
    if (!norm) return 0;
    wchar_t vol[MAX_PATH + 1];
    int ok = 0;
    if (GetVolumePathNameW(norm, vol, MAX_PATH + 1)) {
        wchar_t fs[32];
        if (GetVolumeInformationW(vol, NULL, 0u, NULL, NULL, NULL, fs, 32u)) {
            ok = _wcsicmp(fs, L"NTFS") == 0;
        }
    }
    free(norm);
    return ok;
}

// Exact fallback open-addressing table (UINT64_MAX marks an empty slot).
static int br_seen_fallback_add(BrSeen* s, uint64_t id) {
    uint64_t* slots = s->fallback;
    size_t cap = s->cap;
    if (slots == NULL) {
        cap = 1u << 16;
        slots = (uint64_t*)malloc(cap * sizeof(uint64_t));
        if (!slots) return -1;
        memset(slots, 0xff, cap * sizeof(uint64_t));
        s->fallback = slots;
        s->cap = cap; s->count = 0u;
    }
    if ((s->count + 1u) * 10u >= cap * 7u) {
        size_t ncap = cap * 2u;
        if (ncap < cap) return -1;
        uint64_t* nslots = (uint64_t*)malloc(ncap * sizeof(uint64_t));
        if (!nslots) return -1;
        memset(nslots, 0xff, ncap * sizeof(uint64_t));
        for (size_t i = 0; i < cap; i++) {
            uint64_t k = slots[i];
            if (k == UINT64_MAX) continue;
            size_t h = (size_t)(k * 11400714819323198485ULL) & (ncap - 1u);
            while (nslots[h] != UINT64_MAX) h = (h + 1u) & (ncap - 1u);
            nslots[h] = k;
        }
        free(slots);
        slots = nslots; s->fallback = slots; s->cap = ncap;
    }
    size_t h = (size_t)(id * 11400714819323198485ULL) & (s->cap - 1u);
    for (;;) {
        uint64_t k = slots[h];
        if (k == id) return 1;
        if (k == UINT64_MAX) { slots[h] = id; s->count += 1u; return 0; }
        h = (h + 1u) & (s->cap - 1u);
    }
}

static void br_seen_free_internal(BrSeen* s) {
    if (!s) return;
    if (s->ntfs) {
        if (s->top) {
            for (size_t hi = 0; hi < 65536u; hi++) {
                uint64_t** leaf = s->top[hi];
                if (!leaf) continue;
                for (size_t lo = 0; lo < 65536u; lo++) if (leaf[lo]) free(leaf[lo]);
                free(leaf);
            }
            free(s->top);
        }
    } else {
        free(s->fallback);
    }
    s->magic = 0u;
    free(s);
}

static int br_seen_ntfs_add(BrSeen* s, uint64_t id) {
    uint64_t rec = id & ((1ULL << 48) - 1ULL);
    uint64_t page = rec >> 16;
    uint32_t hi = (uint32_t)(page >> 16);
    uint32_t lo = (uint32_t)(page & 0xffffu);
    uint32_t bit = (uint32_t)(rec & 0xffffu);
    if (s->top == NULL) {
        s->top = (uint64_t***)calloc(65536u, sizeof(uint64_t**));
        if (!s->top) return -1;
    }
    if (s->top[hi] == NULL) {
        s->top[hi] = (uint64_t**)calloc(65536u, sizeof(uint64_t*));
        if (!s->top[hi]) return -1;
    }
    uint64_t** leaf = s->top[hi];
    if (leaf[lo] == NULL) {
        leaf[lo] = (uint64_t*)calloc(1024u, sizeof(uint64_t));
        if (!leaf[lo]) return -1;
    }
    uint64_t* pg = leaf[lo];
    uint64_t mask = 1ULL << (bit & 63u);
    uint64_t* slot = &pg[bit >> 6];
    int already = (*slot & mask) != 0u;
    *slot |= mask;
    return already ? 1 : 0;
}

// ---- FFI ----

uint64_t bloodroot_tree_writer_begin_at(const uint16_t* path, size_t path_len) {
    wchar_t* w = br_dup_wide(path, path_len);
    if (!w) return 0u;
    BrWriter* wr = br_writer_create(w, 0);
    free(w);
    return (uint64_t)(uintptr_t)wr;
}

uint64_t bloodroot_tree_writer_begin_temp(void) {
    wchar_t dir[MAX_PATH + 1];
    DWORD n = GetTempPathW(MAX_PATH + 1, dir);
    if (n == 0u || n > MAX_PATH) return 0u;
    LONG seq = InterlockedIncrement(&br_seq);
    wchar_t name[128];
    swprintf(name, 128u, L"bloodroot-scan-%lu-%ld.bin", (unsigned long)GetCurrentProcessId(), (long)seq);
    wchar_t* path = br_join_suffix(dir, name);
    if (!path) return 0u;
    BrWriter* wr = br_writer_create(path, 1);
    free(path);
    return (uint64_t)(uintptr_t)wr;
}

// Opens an auto-deleted spill file next to the writer's own temporary files.
// The MFT scanner keeps compact file records there while the raw $MFT is read
// once; closing the handle (or process exit) removes it from disk.
int64_t bloodroot_tree_writer_spill_file(uint64_t handle) {
    BrWriter* w = (BrWriter*)(uintptr_t)handle;
    if (!w || w->magic != BR_WRITER_MAGIC || !w->node_path) return 0;
    size_t nl = wcslen(w->node_path);
    const wchar_t suffix[] = L".nodes";
    size_t sl = 6u;
    if (nl <= sl || wcscmp(w->node_path + nl - sl, suffix) != 0) return 0;
    const wchar_t spill_suffix[] = L".mftspill";
    size_t pl = 9u;
    size_t base_len = nl - sl;
    wchar_t* path = (wchar_t*)malloc((base_len + pl + 1u) * sizeof(wchar_t));
    if (!path) return 0;
    memcpy(path, w->node_path, base_len * sizeof(wchar_t));
    memcpy(path + base_len, spill_suffix, (pl + 1u) * sizeof(wchar_t));
    HANDLE h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE | DELETE,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, CREATE_ALWAYS,
        FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
    free(path);
    if (h == INVALID_HANDLE_VALUE) return 0;
    return (int64_t)(uintptr_t)h;
}

uint64_t bloodroot_tree_writer_node(uint64_t handle, const uint8_t* name, size_t name_len,
    uint32_t kind, uint32_t parent, uint64_t size, uint64_t items, uint64_t modified) {
    BrWriter* w = (BrWriter*)(uintptr_t)handle;
    uint64_t ix = UINT64_MAX;
    if (!w || w->magic != BR_WRITER_MAGIC) return UINT64_MAX;
    if (!br_writer_node(w, name, name_len, kind, parent, size, items, modified, &ix)) return UINT64_MAX;
    return ix;
}

int32_t bloodroot_tree_writer_finish_dir(uint64_t handle, uint32_t ix, uint64_t size, uint64_t items,
    const uint64_t* kids, size_t count) {
    BrWriter* w = (BrWriter*)(uintptr_t)handle;
    if (!w || w->magic != BR_WRITER_MAGIC) return -1;
    return br_writer_finish_dir(w, ix, size, items, kids, count) ? 0 : -1;
}

int32_t bloodroot_tree_writer_set_size_items(uint64_t handle, uint32_t ix, uint64_t size, uint64_t items) {
    BrWriter* w = (BrWriter*)(uintptr_t)handle;
    if (!w || w->magic != BR_WRITER_MAGIC || (uint64_t)ix >= w->node_count) return -1;
    BrNode* n = br_writer_node_window(w, (uint64_t)ix);
    if (!n) return -1;
    n->size = size;
    n->items = items;
    return 0;
}

// Allocated bytes are packed into the unused flags/reserved bytes of a v3
// node in 512-byte units (48 bits = 128 TiB), keeping old snapshots readable
// with allocated = 0 (not recorded).
int32_t bloodroot_tree_writer_set_allocated(uint64_t handle, uint32_t ix, uint64_t allocated) {
    BrWriter* w = (BrWriter*)(uintptr_t)handle;
    if (!w || w->magic != BR_WRITER_MAGIC || (uint64_t)ix >= w->node_count) return -1;
    uint64_t units = (allocated + 511u) / 512u;
    if (units > 0x0000FFFFFFFFFFFFULL) units = 0x0000FFFFFFFFFFFFULL;
    BrNode* n = br_writer_node_window(w, (uint64_t)ix);
    if (!n) return -1;
    n->reserved = (uint32_t)(units & 0xFFFFFFFFULL);
    n->flags = (uint16_t)(units >> 32u);
    return 0;
}

uint32_t bloodroot_tree_writer_node_count(uint64_t handle) {
    BrWriter* w = (BrWriter*)(uintptr_t)handle;
    if (!w || w->magic != BR_WRITER_MAGIC || w->node_count > 0xffffffffULL) return 0u;
    return (uint32_t)w->node_count;
}

int32_t bloodroot_tree_writer_node_parent(uint64_t handle, uint32_t ix, uint32_t* parent) {
    BrWriter* w = (BrWriter*)(uintptr_t)handle;
    if (!w || w->magic != BR_WRITER_MAGIC || !parent || (uint64_t)ix >= w->node_count) return -1;
    BrNode* n = br_writer_node_window(w, (uint64_t)ix);
    if (!n) return -1;
    *parent = n->parent;
    return 0;
}

int32_t bloodroot_tree_writer_node_size(uint64_t handle, uint32_t ix, uint64_t* size) {
    BrWriter* w = (BrWriter*)(uintptr_t)handle;
    if (!w || w->magic != BR_WRITER_MAGIC || !size || (uint64_t)ix >= w->node_count) return -1;
    BrNode* n = br_writer_node_window(w, (uint64_t)ix);
    if (!n) return -1;
    *size = n->size;
    return 0;
}

int32_t bloodroot_tree_writer_node_info(uint64_t handle, uint32_t ix, uint32_t* parent, uint64_t* size) {
    BrWriter* w = (BrWriter*)(uintptr_t)handle;
    if (!w || w->magic != BR_WRITER_MAGIC || !parent || !size || (uint64_t)ix >= w->node_count) return -1;
    BrNode* n = br_writer_node_window(w, (uint64_t)ix);
    if (!n) return -1;
    *parent = n->parent;
    *size = n->size;
    return 0;
}

uint64_t bloodroot_tree_allocated(uint64_t handle, uint64_t ix) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    if (!t || t->magic != BR_HANDLE_MAGIC || ix >= t->header.node_count) return 0u;
    const BrNode* n = &t->nodes[ix];
    uint64_t units = (uint64_t)n->reserved | ((uint64_t)n->flags << 32u);
    return units * 512u;
}

int32_t bloodroot_tree_writer_unreadable(uint64_t handle, const uint8_t* path, size_t path_len,
    uint32_t whole, uint64_t errors) {
    BrWriter* w = (BrWriter*)(uintptr_t)handle;
    if (!w || w->magic != BR_WRITER_MAGIC) return -1;
    return br_writer_add_bad(w, path, path_len, whole, errors) ? 0 : -1;
}

uint64_t bloodroot_tree_writer_finish(uint64_t handle, const uint8_t* root, size_t root_len,
    const uint8_t* resolved, size_t resolved_len, const uint8_t* root_path, size_t root_path_len,
    uint64_t saved_at, uint64_t elapsed, uint64_t errors, uint64_t cloud_only) {
    BrWriter* w = (BrWriter*)(uintptr_t)handle;
    if (!w || w->magic != BR_WRITER_MAGIC) return 0u;
    wchar_t* final_path = _wcsdup(w->final_path);
    int ephemeral = w->ephemeral;
    wchar_t* tmp = br_writer_emit_final(w, root, root_len, resolved, resolved_len, root_path, root_path_len,
        saved_at, elapsed, errors, cloud_only);
    if (!final_path || !tmp) { free(final_path); free(tmp); return 0u; }
    DWORD flags = MOVEFILE_WRITE_THROUGH;
    if (!ephemeral) flags |= MOVEFILE_REPLACE_EXISTING;
    if (!MoveFileExW(tmp, final_path, flags)) {
        DeleteFileW(tmp); free(tmp); free(final_path); return 0u;
    }
    free(tmp);
    BrTree* t = br_tree_open_path(final_path, ephemeral);
    free(final_path);
    return (uint64_t)(uintptr_t)t;
}

void bloodroot_tree_writer_abort(uint64_t handle) {
    BrWriter* w = (BrWriter*)(uintptr_t)handle;
    if (w && w->magic == BR_WRITER_MAGIC) br_writer_dispose(w);
}

uint64_t bloodroot_tree_open_any(const uint16_t* path, size_t path_len) {
    wchar_t* wpath = br_dup_wide(path, path_len);
    if (!wpath) return 0u;
    HANDLE probe = CreateFileW(wpath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (probe == INVALID_HANDLE_VALUE) { free(wpath); return 0u; }
    uint32_t head[2] = {0u, 0u};
    DWORD got = 0u;
    if (!ReadFile(probe, head, 8u, &got, NULL) || got != 8u) { CloseHandle(probe); free(wpath); return 0u; }
    CloseHandle(probe);
    if (head[0] == BR_TREE_MAGIC && head[1] == BR_TREE_VERSION) {
        BrTree* t = br_tree_open_path(wpath, 0);
        free(wpath);
        return (uint64_t)(uintptr_t)t;
    }
    if (head[0] != BR_V2_MAGIC || (head[1] != 1u && head[1] != 2u)) { free(wpath); return 0u; }
    uint32_t version = head[1];
    HANDLE src = CreateFileW(wpath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (src == INVALID_HANDLE_VALUE) { free(wpath); return 0u; }
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(src, &sz) || sz.QuadPart < 12) { CloseHandle(src); free(wpath); return 0u; }
    HANDLE sm = CreateFileMappingW(src, NULL, PAGE_READONLY, 0u, 0u, NULL);
    if (!sm) { CloseHandle(src); free(wpath); return 0u; }
    const uint8_t* sb = (const uint8_t*)MapViewOfFile(sm, FILE_MAP_READ, 0u, 0u, (SIZE_T)sz.QuadPart);
    if (!sb) { CloseHandle(sm); CloseHandle(src); free(wpath); return 0u; }
    BrWriter* wr = br_writer_create(wpath, 0);
    if (!wr) { UnmapViewOfFile(sb); CloseHandle(sm); CloseHandle(src); free(wpath); return 0u; }
    BrRead r;
    r.p = sb; r.n = (size_t)sz.QuadPart; r.at = 8u;
    const uint8_t *root = NULL, *resolved = NULL, *root_path = NULL;
    uint32_t root_len = 0u, resolved_len = 0u, root_path_len = 0u;
    uint64_t saved_at = 0u, elapsed = 0u, errors = 0u, cloud_only = 0u, count = 0u;
    int ok = br_rd_text(&r, &root, &root_len) && br_rd_text(&r, &resolved, &resolved_len) &&
        br_rd_text(&r, &root_path, &root_path_len) && br_rd_u64(&r, &saved_at) && br_rd_u64(&r, &elapsed) &&
        br_rd_u64(&r, &errors) && br_rd_u64(&r, &cloud_only) && br_rd_u64(&r, &count);
    if (!ok || count == 0u || count > BR_MAX_NODES) ok = 0;
    for (uint64_t i = 0; ok && i < count; i++) {
        const uint8_t* name = NULL; uint32_t name_len = 0u;
        uint8_t kind = 0u; uint64_t parent = 0u, size = 0u, items = 0u, modified = 0u; uint32_t cc = 0u;
        if (!br_rd_text(&r, &name, &name_len) || !br_rd_u8(&r, &kind) || kind > 2u ||
            !br_rd_u64(&r, &parent) || !br_rd_u64(&r, &size) || !br_rd_u64(&r, &items)) { ok = 0; break; }
        if (version >= 2u) { if (!br_rd_u64(&r, &modified)) { ok = 0; break; } }
        if (!br_rd_u32(&r, &cc) || cc > count) { ok = 0; break; }
        size_t raw_pos = r.at;
        if ((uint64_t)cc > (uint64_t)((r.n - r.at) / 8u)) { ok = 0; break; }
        r.at += (size_t)cc * 8u;
        uint32_t parent32 = UINT32_MAX;
        if (parent != UINT64_MAX) { if (parent >= count) { ok = 0; break; } parent32 = (uint32_t)parent; }
        uint64_t node_ix = UINT64_MAX;
        if (!br_writer_node(wr, name, name_len, (uint32_t)kind, parent32, size, items, modified, &node_ix) || node_ix != i) { ok = 0; break; }
        if (!br_writer_children_u64_source(wr, (uint32_t)node_ix, sb + raw_pos, (size_t)cc, count)) { ok = 0; break; }
    }
    if (ok) {
        uint32_t bad_count = 0u;
        if (!br_rd_u32(&r, &bad_count)) ok = 0;
        for (uint32_t i = 0; ok && i < bad_count; i++) {
            const uint8_t* p = NULL; uint32_t plen = 0u; uint8_t whole = 0u; uint64_t errs = 0u;
            if (!br_rd_text(&r, &p, &plen) || !br_rd_u8(&r, &whole) || !br_rd_u64(&r, &errs) ||
                !br_writer_add_bad(wr, p, plen, whole != 0u ? 1u : 0u, errs)) { ok = 0; break; }
        }
    }
    wchar_t* finaltmp = NULL;
    if (ok) {
        finaltmp = br_writer_emit_final(wr, root, root_len, resolved, resolved_len, root_path, root_path_len,
            saved_at, elapsed, errors, cloud_only);
        wr = NULL;
        if (!finaltmp) ok = 0;
    }
    if (wr) br_writer_dispose(wr);
    UnmapViewOfFile(sb); CloseHandle(sm); CloseHandle(src);
    if (ok) {
        if (!MoveFileExW(finaltmp, wpath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(finaltmp); ok = 0;
        }
        free(finaltmp);
    }
    BrTree* t = ok ? br_tree_open_path(wpath, 0) : NULL;
    free(wpath);
    return (uint64_t)(uintptr_t)t;
}

void bloodroot_tree_close(uint64_t handle) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    if (t && t->magic == BR_HANDLE_MAGIC) br_tree_close_internal(t);
}

uint64_t bloodroot_tree_count(uint64_t handle) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    return (t && t->magic == BR_HANDLE_MAGIC) ? t->header.node_count : 0u;
}

int32_t bloodroot_tree_meta(uint64_t handle, uint64_t ix, BrMeta* out) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    if (!t || t->magic != BR_HANDLE_MAGIC || !out || ix >= t->header.node_count) return 0;
    const BrNode* n = &t->nodes[ix];
    out->size = n->size; out->items = n->items; out->modified = n->modified;
    out->parent = n->parent == UINT32_MAX ? -1 : (int64_t)n->parent;
    out->kind = n->kind; out->child_count = n->child_count; out->name_len = n->name_len; out->pad = 0u;
    return 1;
}

int32_t bloodroot_tree_name_copy(uint64_t handle, uint64_t ix, uint8_t* out, size_t cap) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    if (!t || t->magic != BR_HANDLE_MAGIC || ix >= t->header.node_count) return -1;
    const BrNode* n = &t->nodes[ix];
    if ((uint64_t)n->name_off > t->header.names_len || (uint64_t)n->name_len > t->header.names_len - n->name_off) return -1;
    if (cap < n->name_len) return -2;
    if (n->name_len > 0u) memcpy(out, t->names + n->name_off, n->name_len);
    return (int32_t)n->name_len;
}

int32_t bloodroot_tree_children_fill(uint64_t handle, uint64_t ix, uint64_t* out, size_t cap) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    if (!t || t->magic != BR_HANDLE_MAGIC || ix >= t->header.node_count) return -1;
    const BrNode* n = &t->nodes[ix];
    uint64_t start = n->child_start, cnt = n->child_count;
    if (start + cnt > t->header.edge_count || start + cnt < start) return -1;
    if (cap < cnt) return -2;
    for (uint64_t i = 0; i < cnt; i++) {
        uint32_t c = t->edges[start + i];
        if ((uint64_t)c >= t->header.node_count) return -1;
        out[i] = (uint64_t)c;
    }
    return (int32_t)cnt;
}

int32_t bloodroot_tree_text_copy(uint64_t handle, uint32_t which, uint8_t* out, size_t cap) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    if (!t || t->magic != BR_HANDLE_MAGIC || which > 2u) return -1;
    uint32_t off = 0u, len = 0u;
    if (which == 0u) { off = t->header.root_off; len = t->header.root_len; }
    else if (which == 1u) { off = t->header.resolved_off; len = t->header.resolved_len; }
    else { off = t->header.root_path_off; len = t->header.root_path_len; }
    if ((uint64_t)off > t->header.names_len || (uint64_t)len > t->header.names_len - off) return -1;
    if (cap < len) return -2;
    if (len > 0u) memcpy(out, t->names + off, len);
    return (int32_t)len;
}

uint64_t bloodroot_tree_saved_at(uint64_t handle) {
    BrTree* t = (BrTree*)(uintptr_t)handle; return (t && t->magic == BR_HANDLE_MAGIC) ? t->header.saved_at : 0u;
}
uint64_t bloodroot_tree_elapsed(uint64_t handle) {
    BrTree* t = (BrTree*)(uintptr_t)handle; return (t && t->magic == BR_HANDLE_MAGIC) ? t->header.elapsed : 0u;
}
uint64_t bloodroot_tree_errors(uint64_t handle) {
    BrTree* t = (BrTree*)(uintptr_t)handle; return (t && t->magic == BR_HANDLE_MAGIC) ? t->header.errors : 0u;
}
uint64_t bloodroot_tree_cloud_only(uint64_t handle) {
    BrTree* t = (BrTree*)(uintptr_t)handle; return (t && t->magic == BR_HANDLE_MAGIC) ? t->header.cloud_only : 0u;
}
uint32_t bloodroot_tree_bad_count(uint64_t handle) {
    BrTree* t = (BrTree*)(uintptr_t)handle; return (t && t->magic == BR_HANDLE_MAGIC) ? (uint32_t)t->header.bad_count : 0u;
}

int32_t bloodroot_tree_bad_meta(uint64_t handle, uint32_t index, BrBadMeta* out) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    if (!t || t->magic != BR_HANDLE_MAGIC || !out || (uint64_t)index >= t->header.bad_count) return 0;
    const BrBad* b = &t->bads[index];
    if (b->path_off > t->header.names_len || (uint64_t)b->path_len > t->header.names_len - b->path_off) return 0;
    out->path_len = b->path_len; out->errors = b->errors; out->whole = b->whole; out->pad = 0u;
    return 1;
}

int32_t bloodroot_tree_bad_copy(uint64_t handle, uint32_t index, uint8_t* out, size_t cap) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    if (!t || t->magic != BR_HANDLE_MAGIC || (uint64_t)index >= t->header.bad_count) return -1;
    const BrBad* b = &t->bads[index];
    if (b->path_off > t->header.names_len || (uint64_t)b->path_len > t->header.names_len - b->path_off) return -1;
    if (cap < b->path_len) return -2;
    if (b->path_len > 0u) memcpy(out, t->names + b->path_off, b->path_len);
    return (int32_t)b->path_len;
}

int32_t bloodroot_tree_set_size_items(uint64_t handle, uint64_t ix, uint64_t size, uint64_t items) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    if (!t || t->magic != BR_HANDLE_MAGIC || ix >= t->header.node_count || !br_tree_ensure_writable(t)) return -1;
    t->nodes[ix].size = size; t->nodes[ix].items = items;
    return 0;
}

int32_t bloodroot_tree_set_parent(uint64_t handle, uint64_t ix, uint32_t parent) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    if (!t || t->magic != BR_HANDLE_MAGIC || ix >= t->header.node_count || !br_tree_ensure_writable(t)) return -1;
    if (parent != UINT32_MAX && (uint64_t)parent >= t->header.node_count) return -1;
    t->nodes[ix].parent = parent;
    return 0;
}

int32_t bloodroot_tree_set_name(uint64_t handle, uint64_t ix, const uint8_t* name, size_t len) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    if (!t || t->magic != BR_HANDLE_MAGIC || ix >= t->header.node_count || !br_tree_ensure_writable(t)) return -1;
    if (t->header.names_len + (uint64_t)len > t->header.names_cap || len > 0xffffffffULL) return -1;
    uint64_t off = t->header.names_len;
    if (len > 0u) memcpy(t->names + off, name, len);
    t->nodes[ix].name_off = off; t->nodes[ix].name_len = (uint32_t)len;
    t->header.names_len += (uint64_t)len;
    return 0;
}

int64_t bloodroot_tree_push_node(uint64_t handle, const uint8_t* name, size_t len,
    uint32_t kind, uint32_t parent, uint64_t size, uint64_t items, uint64_t modified) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    if (!t || t->magic != BR_HANDLE_MAGIC || kind > 2u || !br_tree_ensure_writable(t)) return -1;
    if (t->header.node_count >= t->header.node_cap || parent != UINT32_MAX && (uint64_t)parent >= t->header.node_count) return -1;
    if (t->header.names_len + (uint64_t)len > t->header.names_cap || len > 0xffffffffULL) return -1;
    uint64_t ix = t->header.node_count;
    uint64_t off = t->header.names_len;
    if (len > 0u) memcpy(t->names + off, name, len);
    t->header.names_len += (uint64_t)len;
    BrNode* n = &t->nodes[ix];
    memset(n, 0, sizeof(*n));
    n->name_off = off; n->name_len = (uint32_t)len; n->parent = parent; n->size = size; n->items = items;
    n->modified = modified; n->kind = (uint16_t)kind;
    t->header.node_count += 1u;
    return (int64_t)ix;
}

int32_t bloodroot_tree_set_children(uint64_t handle, uint64_t ix, const uint64_t* kids, size_t count) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    if (!t || t->magic != BR_HANDLE_MAGIC || ix >= t->header.node_count || count > 0xffffffffULL || !br_tree_ensure_writable(t)) return -1;
    BrNode* n = &t->nodes[ix];
    for (size_t i = 0; i < count; i++) {
        if (kids[i] >= t->header.node_count) return -1;
    }
    uint64_t start = n->child_start;
    if (count > n->child_count || start + n->child_count > t->header.edge_count) {
        start = t->header.edge_count;
        if (start + (uint64_t)count > t->header.edge_cap) return -1;
        t->header.edge_count = start + (uint64_t)count;
    }
    for (size_t i = 0; i < count; i++) t->edges[start + i] = (uint32_t)kids[i];
    n->child_start = (uint32_t)start;
    n->child_count = (uint32_t)count;
    return 0;
}

static int br_is_remainder_name(const uint8_t* s, uint32_t n) {
    static const char* tails[] = { "Not scanned yet", "Not readable", "Snapshots and unreadable" };
    for (int i = 0; i < 3; i++) {
        size_t len = strlen(tails[i]);
        if ((size_t)n == len && memcmp(s, tails[i], len) == 0) return 1;
    }
    return 0;
}

static int br_child_after(BrTree* t, uint32_t ia, uint32_t ib) {
    const BrNode* a = &t->nodes[ia];
    const BrNode* b = &t->nodes[ib];
    int ta = a->kind == 2u && br_is_remainder_name(t->names + a->name_off, a->name_len);
    int tb = b->kind == 2u && br_is_remainder_name(t->names + b->name_off, b->name_len);
    if (ta != tb) return ta ? 0 : 1; // a after b when a is tail
    if (a->size != b->size) return a->size > b->size ? 1 : 0;
    return 1; // stable: a before b on tie
}

int32_t bloodroot_tree_sort_children(uint64_t handle, uint64_t ix) {
    BrTree* t = (BrTree*)(uintptr_t)handle;
    if (!t || t->magic != BR_HANDLE_MAGIC || ix >= t->header.node_count || !br_tree_ensure_writable(t)) return -1;
    BrNode* n = &t->nodes[ix];
    uint64_t start = n->child_start, count = n->child_count;
    if (start + count > t->header.edge_count) return -1;
    if (count < 2u) return 0;
    uint32_t* src = t->edges + start;
    uint32_t* tmp = (uint32_t*)malloc((size_t)count * sizeof(uint32_t));
    if (!tmp) return -1;
    size_t width;
    for (width = 1u; width < count; width *= 2u) {
        size_t i;
        for (i = 0u; i < count; i += width * 2u) {
            size_t l = i, m = i + width < count ? i + width : count, r = i + width * 2u < count ? i + width * 2u : count;
            size_t a = l, b = m, o = l;
            while (a < m && b < r) tmp[o++] = br_child_after(t, src[a], src[b]) ? src[a++] : src[b++];
            while (a < m) tmp[o++] = src[a++];
            while (b < r) tmp[o++] = src[b++];
        }
        memcpy(src, tmp, (size_t)count * sizeof(uint32_t));
    }
    free(tmp);
    return 0;
}

uint64_t bloodroot_seen_new(const uint16_t* root, size_t len) {
    BrSeen* s = (BrSeen*)calloc(1u, sizeof(BrSeen));
    if (!s) return 0u;
    s->magic = BR_SEEN_MAGIC;
    s->ntfs = br_is_ntfs_root(root, len);
    return (uint64_t)(uintptr_t)s;
}

int32_t bloodroot_seen_add(uint64_t handle, uint64_t file_id) {
    BrSeen* s = (BrSeen*)(uintptr_t)handle;
    if (!s || s->magic != BR_SEEN_MAGIC) return -1;
    if (s->ntfs) return br_seen_ntfs_add(s, file_id);
    return br_seen_fallback_add(s, file_id);
}

void bloodroot_seen_free(uint64_t handle) {
    BrSeen* s = (BrSeen*)(uintptr_t)handle;
    if (s && s->magic == BR_SEEN_MAGIC) br_seen_free_internal(s);
}
