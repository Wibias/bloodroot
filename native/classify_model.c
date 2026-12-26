// Runtime weights for the path-classifier: XPRESS-decompressed once into a
// private buffer, then scored over the sparse feature indices sent by Blood.

#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "classify_model_data.inc"

typedef LONG(NTAPI* RtlDecompressBufferFn)(
    USHORT format, PUCHAR uncompressed, ULONG uncompressed_cap,
    PUCHAR compressed, ULONG compressed_len, PULONG final_len);

static INIT_ONCE g_model_once = INIT_ONCE_STATIC_INIT;
static uint8_t* g_model_weights = NULL;

static BOOL CALLBACK load_model(PINIT_ONCE once, PVOID param, PVOID* context) {
    (void)once;
    (void)param;
    (void)context;
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll) return FALSE;
    RtlDecompressBufferFn decompress =
        (RtlDecompressBufferFn)(void*)GetProcAddress(ntdll, "RtlDecompressBuffer");
    if (!decompress) return FALSE;
    uint8_t* buffer = (uint8_t*)malloc(BLOODROOT_MODEL_RAW_BYTES);
    if (!buffer) return FALSE;
    ULONG got = 0u;
    LONG status = decompress(
        3u, buffer, BLOODROOT_MODEL_RAW_BYTES,
        (PUCHAR)BLOODROOT_MODEL_PACKED, BLOODROOT_MODEL_PACKED_BYTES, &got);
    if (status != 0 || got != BLOODROOT_MODEL_RAW_BYTES) {
        free(buffer);
        return FALSE;
    }
    g_model_weights = buffer;
    return TRUE;
}

// Scores sparse feature buckets into nine little-endian float32 values.
// Returns 0 on success.
int32_t bloodroot_model_scores(const uint64_t* indices, size_t count, uint8_t* out) {
    if (!out || (count > 0u && !indices)) return -1;
    if (!InitOnceExecuteOnce(&g_model_once, load_model, NULL, NULL) || !g_model_weights) return -2;
    int32_t sums[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    for (size_t i = 0u; i < count; i++) {
        uint64_t bucket = indices[i];
        if (bucket >= 65536ULL) continue;
        const int8_t* row = (const int8_t*)(g_model_weights + (size_t)bucket * 9u);
        for (int k = 0; k < 9; k++) sums[k] += (int32_t)row[k];
    }
    for (int k = 0; k < 9; k++) {
        float value = (float)sums[k];
        memcpy(out + (size_t)k * 4u, &value, 4u);
    }
    return 0;
}
