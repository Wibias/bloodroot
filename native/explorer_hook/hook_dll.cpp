#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <propsys.h>
#include <propvarutil.h>
#include <atomic>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <cwctype>

#include "hook_config.h"
#include "MinHook.h"

namespace {

const GUID kStorage = {0xB725F130, 0x47EF, 0x101A, {0xA5, 0xF1, 0x02, 0x60, 0x8C, 0x9E, 0xEB, 0xAC}};
const PROPERTYKEY kPKeySize = {kStorage, 12};

bool IsSizeKey(const PROPERTYKEY* key) {
    return key && IsEqualGUID(key->fmtid, kStorage) && key->pid == 12u;
}

HMODULE g_module = nullptr;
HMODULE g_storage = nullptr;
bool g_hooks_created = false;
std::atomic<bool> g_running{false};
std::thread* g_worker = nullptr;
std::thread* g_control = nullptr;

std::atomic<bool> g_stop{false};
std::mutex g_lifecycle_mutex;
std::mutex g_mutex;
std::condition_variable g_cv;

thread_local bool tls_in_prepare = false;
thread_local bool tls_in_do = false;
thread_local bool tls_in_item_get_size = false;

using GetSizeFn = HRESULT(WINAPI*)(void*, const ITEMID_CHILD*, const void*, PROPVARIANT*);
using PrepareFn = HRESULT(WINAPI*)(void*);
using DoFn = HRESULT(WINAPI*)(void*);
using ItemGetValueFn = HRESULT(WINAPI*)(void*, const void*, int, const PROPERTYKEY*, PROPVARIANT*, int*);
using GetItemPropertyFn = HRESULT(WINAPI*)(void*, void*, const void*, int, const PROPERTYKEY*, int*, PROPVARIANT*);

GetSizeFn original_get_size = nullptr;
PrepareFn original_prepare = nullptr;
DoFn original_do = nullptr;
ItemGetValueFn original_item_get = nullptr;
GetItemPropertyFn original_get_item_prop = nullptr;

struct CacheEntry {
    bool has_value = false;
    bool pending = false;
    uint64_t size = 0;
    uint64_t expires = 0;
};

std::unordered_map<std::wstring, CacheEntry> g_cache;
std::deque<std::wstring> g_queue;

std::wstring LowerPath(const std::wstring& path) {
    std::wstring out = path;
    for (auto& ch : out) ch = (wchar_t)towlower(ch);
    return out;
}

bool IsLocalPath(const std::wstring& path) {
    if (path.size() < 4u) return false;
    if (path[0] == L'\\' || path[0] == L'/') return false;
    return ((path[0] >= L'A' && path[0] <= L'Z') || (path[0] >= L'a' && path[0] <= L'z')) &&
           path[1] == L':' && (path[2] == L'\\' || path[2] == L'/');
}

bool IsLocalDirectory(const std::wstring& path) {
    if (!IsLocalPath(path)) return false;
    DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) return false;
    if ((attrs & FILE_ATTRIBUTE_DIRECTORY) == 0u) return false;
    if ((attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0u) return false;
    wchar_t root[4] = {path[0], L':', L'\\', 0};
    if (GetDriveTypeW(root) == DRIVE_REMOTE) return false;
    return true;
}

bool GetPathFromItem(void* self, const ITEMID_CHILD* child, std::wstring& out) {
    if (!self || !child) return false;
    IShellFolder* folder = nullptr;
    if (FAILED(reinterpret_cast<IUnknown*>(self)->QueryInterface(IID_PPV_ARGS(&folder))) || !folder) return false;
    STRRET str = {};
    HRESULT hr = folder->GetDisplayNameOf(child, SHGDN_FORPARSING, &str);
    folder->Release();
    if (FAILED(hr)) return false;
    wchar_t buf[32768];
    if (FAILED(StrRetToBufW(&str, child, buf, 32768))) return false;
    std::wstring path(buf);
    if (path.rfind(L"\\\\?\\", 0) == 0) path.erase(0, 4);
    if (path.size() > 1u && path.back() == L'\\' && path[path.size() - 2u] != L':') path.pop_back();
    if (!IsLocalPath(path)) return false;
    out = std::move(path);
    return true;
}

bool ScanFolder(const std::wstring& root, uint64_t& total) {
    total = 0;
    std::vector<std::wstring> stack;
    stack.push_back(root);
    uint64_t dirs = 0;
    uint64_t entries = 0;
    while (!stack.empty()) {
        if (g_stop.load(std::memory_order_relaxed)) return false;
        std::wstring dir = std::move(stack.back());
        stack.pop_back();
        if (++dirs > 262144u) return false;
        std::wstring pattern = dir;
        if (pattern.empty() || pattern.back() != L'\\') pattern.push_back(L'\\');
        pattern.push_back(L'*');
        WIN32_FIND_DATAW data{};
        HANDLE find = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (find == INVALID_HANDLE_VALUE) {
            if (dir == root) return false;
            continue;
        }
        do {
            if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
                if (stack.size() < 8192u) {
                    std::wstring child = dir;
                    if (child.empty() || child.back() != L'\\') child.push_back(L'\\');
                    child += data.cFileName;
                    stack.push_back(std::move(child));
                }
            } else {
                uint64_t size = (static_cast<uint64_t>(data.nFileSizeHigh) << 32u) | static_cast<uint64_t>(data.nFileSizeLow);
                if (UINT64_MAX - total < size) return false;
                total += size;
            }
            if ((++entries & 0x3FFu) == 0u && g_stop.load(std::memory_order_relaxed)) {
                FindClose(find);
                return false;
            }
        } while (FindNextFileW(find, &data));
        FindClose(find);
    }
    return true;
}

void NotifyFolderChanged(const std::wstring& path) {
    SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW | SHCNF_FLUSHNOWAIT, path.c_str(), nullptr);
    std::wstring parent = path;
    size_t slash = parent.find_last_of(L"\\/");
    if (slash != std::wstring::npos && slash >= 3u) {
        parent.resize(slash);
        SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW | SHCNF_FLUSHNOWAIT, parent.c_str(), nullptr);
    }
}

void WorkerLoop() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    for (;;) {
        std::wstring path;
        {
            std::unique_lock<std::mutex> lock(g_mutex);
            g_cv.wait(lock, [] { return g_stop.load() || !g_queue.empty(); });
            if (g_stop.load() && g_queue.empty()) break;
            if (g_stop.load()) break;
            path = std::move(g_queue.front());
            g_queue.pop_front();
        }
        uint64_t total = 0;
        bool ok = ScanFolder(path, total);
        uint64_t now = GetTickCount64();
        std::wstring key = LowerPath(path);
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            auto it = g_cache.find(key);
            if (it != g_cache.end()) {
                it->second.pending = false;
                if (ok) {
                    it->second.has_value = true;
                    it->second.size = total;
                    it->second.expires = now + 60000u;
                } else {
                    it->second.has_value = false;
                    it->second.expires = now + 2000u;
                }
            }
            if (g_cache.size() > 2048u) {
                for (auto c = g_cache.begin(); c != g_cache.end() && g_cache.size() > 1024u;) {
                    if (!c->second.pending && c->second.expires <= now) c = g_cache.erase(c);
                    else ++c;
                }
            }
        }
        if (ok && !g_stop.load()) NotifyFolderChanged(path);
    }
}

bool LookupOrQueue(const std::wstring& path, uint64_t& size) {
    uint64_t now = GetTickCount64();
    std::wstring key = LowerPath(path);
    std::lock_guard<std::mutex> lock(g_mutex);
    auto& entry = g_cache[key];
    if (entry.has_value && entry.expires > now) {
        size = entry.size;
        return true;
    }
    if (entry.pending) return false;
    if (entry.expires > now) return false;
    if (g_queue.size() >= 512u) return false;
    entry.pending = true;
    g_queue.push_back(path);
    g_cv.notify_one();
    return false;
}

HRESULT WINAPI HookGetSize(void* self, const ITEMID_CHILD* child, const void* idf, PROPVARIANT* pv) {
    if (!original_get_size) return E_FAIL;
    HRESULT hr = original_get_size(self, child, idf, pv);
    if (FAILED(hr) || !pv || pv->vt != VT_EMPTY || tls_in_prepare || tls_in_do) return hr;
    std::wstring path;
    if (!GetPathFromItem(self, child, path) || !IsLocalDirectory(path)) return hr;
    uint64_t size = 0;
    if (LookupOrQueue(path, size)) {
        pv->vt = VT_UI8;
        pv->uhVal.QuadPart = size;
    }
    return S_OK;
}

HRESULT WINAPI HookPrepare(void* self) {
    if (!original_prepare) return E_FAIL;
    tls_in_prepare = true;
    HRESULT hr = original_prepare(self);
    tls_in_prepare = false;
    return hr;
}

HRESULT WINAPI HookDo(void* self) {
    if (!original_do) return E_FAIL;
    tls_in_do = true;
    HRESULT hr = original_do(self);
    tls_in_do = false;
    return hr;
}

HRESULT WINAPI HookItemGetValue(void* self, const void* key, int mode, const PROPERTYKEY* pkey, PROPVARIANT* pv, int* state) {
    if (!original_item_get) return E_FAIL;
    bool prev = tls_in_item_get_size;
    tls_in_item_get_size = IsSizeKey(pkey);
    HRESULT hr = original_item_get(self, key, mode, pkey, pv, state);
    tls_in_item_get_size = prev;
    return hr;
}

HRESULT WINAPI HookGetItemProperty(void* self, void* store, const void* key, int gip_type, const PROPERTYKEY* pkey, int* dirty, PROPVARIANT* pv) {
    if (!original_get_item_prop) return E_FAIL;
    HRESULT hr = original_get_item_prop(self, store, key, gip_type, pkey, dirty, pv);
    if (!tls_in_item_get_size || gip_type == 0 || (SUCCEEDED(hr) && !(dirty && *dirty)) || !IsSizeKey(pkey)) return hr;
    if (pv) PropVariantClear(pv);
    hr = original_get_item_prop(self, store, key, 0, pkey, nullptr, pv);
    if (SUCCEEDED(hr) && dirty) *dirty = 0;
    return hr;
}

void StopHooks() {
    std::lock_guard<std::mutex> life(g_lifecycle_mutex);
    if (!g_running.load()) return;
    g_stop.store(true);
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_queue.clear();
    }
    g_cv.notify_all();
    if (g_worker && g_worker->joinable()) g_worker->join();
    if (g_hooks_created) MH_DisableHook(MH_ALL_HOOKS);
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_cache.clear();
    }
    g_stop.store(false);
    g_running.store(false);
    if (g_control && g_control->joinable()) {
        if (g_control->get_id() == std::this_thread::get_id()) g_control->detach();
        else g_control->join();
    }
}

void ControlLoop(DWORD watcher_pid) {
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, watcher_pid);
    if (h) {
        WaitForSingleObject(h, INFINITE);
        CloseHandle(h);
    } else {
        Sleep(1000);
    }
    StopHooks();
}

bool ValidateModule(HMODULE mod, const BloodrootHookConfig& cfg) {
    if (!mod) return false;
    auto* base = reinterpret_cast<const unsigned char*>(mod);
    auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    return nt->FileHeader.TimeDateStamp == cfg.timestamp &&
           nt->OptionalHeader.SizeOfImage == cfg.image_size;
}

bool ReadConfig(const wchar_t* path, BloodrootHookConfig& cfg) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD got = 0;
    BOOL ok = ReadFile(file, &cfg, sizeof(cfg), &got, nullptr);
    CloseHandle(file);
    return ok && got == sizeof(cfg) && cfg.magic == BROOT_HOOK_CONFIG_MAGIC && cfg.version == BROOT_HOOK_CONFIG_VERSION;
}

bool CreateHooks(const BloodrootHookConfig& cfg) {
    g_storage = GetModuleHandleW(L"windows.storage.dll");
    if (!g_storage) {
        wchar_t sys[MAX_PATH];
        UINT n = GetSystemDirectoryW(sys, MAX_PATH);
        if (n == 0 || n + 24u >= MAX_PATH) return false;
        wcscat_s(sys, L"\\windows.storage.dll");
        g_storage = LoadLibraryExW(sys, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    }
    if (!ValidateModule(g_storage, cfg)) return false;
    auto* base = reinterpret_cast<unsigned char*>(g_storage);
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return false;
    LPVOID targets[5] = {
        base + cfg.rva_get_size, base + cfg.rva_prepare, base + cfg.rva_do,
        base + cfg.rva_item_get, base + cfg.rva_get_item_prop,
    };
    bool created[5] = {false, false, false, false, false};
    bool ok = true;
    if (ok) { ok = MH_CreateHook(targets[0], reinterpret_cast<LPVOID>(&HookGetSize), reinterpret_cast<LPVOID*>(&original_get_size)) == MH_OK; created[0] = ok; }
    if (ok) { ok = MH_CreateHook(targets[1], reinterpret_cast<LPVOID>(&HookPrepare), reinterpret_cast<LPVOID*>(&original_prepare)) == MH_OK; created[1] = ok; }
    if (ok) { ok = MH_CreateHook(targets[2], reinterpret_cast<LPVOID>(&HookDo), reinterpret_cast<LPVOID*>(&original_do)) == MH_OK; created[2] = ok; }
    if (ok) { ok = MH_CreateHook(targets[3], reinterpret_cast<LPVOID>(&HookItemGetValue), reinterpret_cast<LPVOID*>(&original_item_get)) == MH_OK; created[3] = ok; }
    if (ok) { ok = MH_CreateHook(targets[4], reinterpret_cast<LPVOID>(&HookGetItemProperty), reinterpret_cast<LPVOID*>(&original_get_item_prop)) == MH_OK; created[4] = ok; }
    if (!ok) {
        for (int i = 0; i < 5; ++i) if (created[i]) MH_RemoveHook(targets[i]);
        MH_Uninitialize();
        return false;
    }
    g_hooks_created = true;
    return true;
}

bool StartHook(const wchar_t* config_path, DWORD watcher_pid) {
    std::lock_guard<std::mutex> life(g_lifecycle_mutex);
    if (g_running.load()) return true;
    BloodrootHookConfig cfg{};
    if (!ReadConfig(config_path, cfg)) return false;
    if (!g_hooks_created) {
        if (!CreateHooks(cfg)) return false;
    } else if (!ValidateModule(g_storage, cfg)) {
        return false;
    }
    g_stop.store(false);
    if (MH_EnableHook(MH_ALL_HOOKS) != MH_OK) return false;
    g_worker = new std::thread(WorkerLoop);
    g_control = new std::thread(ControlLoop, watcher_pid);
    g_running = true;
    return true;
}

} // namespace

extern "C" __declspec(dllexport) DWORD WINAPI BloodrootHookStart(BloodrootHookStartRequest* req) {
    if (!req || req->config_path[0] == 0) return 0;
    return StartHook(req->config_path, req->watcher_pid) ? 1u : 0u;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}

