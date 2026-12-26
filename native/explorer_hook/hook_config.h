#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BROOT_HOOK_CONFIG_MAGIC 0x4B485242u
#define BROOT_HOOK_CONFIG_VERSION 1u

typedef struct BloodrootHookConfig {
    uint32_t magic;
    uint32_t version;
    uint32_t timestamp;
    uint32_t image_size;
    uint64_t rva_get_size;
    uint64_t rva_prepare;
    uint64_t rva_do;
    uint64_t rva_item_get;
    uint64_t rva_get_item_prop;
} BloodrootHookConfig;

typedef struct BloodrootHookStartRequest {
    uint32_t watcher_pid;
    uint32_t reserved;
    wchar_t config_path[1024];
} BloodrootHookStartRequest;

#ifdef __cplusplus
}
#endif

