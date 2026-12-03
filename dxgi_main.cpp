#include <windows.h>
#include <dxgi1_4.h>
#include <cstring>

static SIZE_T g_VramBytes = 0;
static HMODULE g_RealDxgi = nullptr;

static decltype(&CreateDXGIFactory)  Real_CreateDXGIFactory  = nullptr;
static decltype(&CreateDXGIFactory1) Real_CreateDXGIFactory1 = nullptr;
static decltype(&CreateDXGIFactory2) Real_CreateDXGIFactory2 = nullptr;

static HRESULT(STDMETHODCALLTYPE* Real_GetDesc)(IDXGIAdapter*, DXGI_ADAPTER_DESC*)                                                           = nullptr;
static HRESULT(STDMETHODCALLTYPE* Real_GetDesc1)(IDXGIAdapter1*, DXGI_ADAPTER_DESC1*)                                                        = nullptr;
static HRESULT(STDMETHODCALLTYPE* Real_QueryVideoMemoryInfo)(IDXGIAdapter3*, UINT, DXGI_MEMORY_SEGMENT_GROUP, DXGI_QUERY_VIDEO_MEMORY_INFO*) = nullptr;

void LoadConfig(HMODULE hMod) {
    char path[MAX_PATH] = { 0 };
    if (!GetModuleFileNameA(hMod, path, MAX_PATH)) return;
    char* slash = std::strrchr(path, '\\');
    if (!slash) return;
    std::strcpy(slash + 1, "dxgi.ini");
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return;

    UINT vramMB = GetPrivateProfileIntA("VRAM_Profile", "Reported_VRAM_MB", 0, path);
    if (vramMB > 0) g_VramBytes = static_cast<SIZE_T>(vramMB) * 1024ULL * 1024ULL;
}

void PatchSlot(void** vtable, int idx, void* hook, void** orig) {
    if (!vtable || !vtable[idx] || vtable[idx] == hook) return;
    if (orig && !*orig) *orig = vtable[idx];
    DWORD old;
    if (VirtualProtect(&vtable[idx], sizeof(void*), PAGE_READWRITE, &old)) {
        vtable[idx] = hook;
        VirtualProtect(&vtable[idx], sizeof(void*), old, &old);
    }
}

HRESULT STDMETHODCALLTYPE H_GetDesc(IDXGIAdapter* p, DXGI_ADAPTER_DESC* d) {
    HRESULT hr = Real_GetDesc(p, d);
    if (SUCCEEDED(hr) && d && g_VramBytes > 0 && d->DedicatedVideoMemory > 0 && d->DedicatedVideoMemory < g_VramBytes)
        d->DedicatedVideoMemory = g_VramBytes;
    return hr;
}

HRESULT STDMETHODCALLTYPE H_GetDesc1(IDXGIAdapter1* p, DXGI_ADAPTER_DESC1* d) {
    HRESULT hr = Real_GetDesc1(p, d);
    if (SUCCEEDED(hr) && d && g_VramBytes > 0 && !(d->Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && d->DedicatedVideoMemory < g_VramBytes)
        d->DedicatedVideoMemory = g_VramBytes;
    return hr;
}

HRESULT STDMETHODCALLTYPE H_QueryMem(IDXGIAdapter3* p, UINT node, DXGI_MEMORY_SEGMENT_GROUP group, DXGI_QUERY_VIDEO_MEMORY_INFO* info) {
    HRESULT hr = Real_QueryVideoMemoryInfo(p, node, group, info);
    if (SUCCEEDED(hr) && info && g_VramBytes > 0 && group == DXGI_MEMORY_SEGMENT_GROUP_LOCAL && info->Budget < g_VramBytes)
        info->Budget = g_VramBytes;
    return hr;
}

void PatchFactory(void* ppFactory) {
    if (!ppFactory || g_VramBytes == 0) return;
    IDXGIFactory1* fac = nullptr;
    if (FAILED(reinterpret_cast<IUnknown*>(ppFactory)->QueryInterface(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&fac))) || !fac) return;

    IDXGIAdapter1* ad = nullptr;
    for (UINT i = 0; SUCCEEDED(fac->EnumAdapters1(i, &ad)) && ad; ++i) {
        DXGI_ADAPTER_DESC1 desc = {};
        if (SUCCEEDED(ad->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
            void** vt = *reinterpret_cast<void***>(ad);
            PatchSlot(vt, 8,  (void*)&H_GetDesc,  (void**)&Real_GetDesc);
            PatchSlot(vt, 10, (void*)&H_GetDesc1, (void**)&Real_GetDesc1);
            PatchSlot(vt, 14, (void*)&H_QueryMem, (void**)&Real_QueryVideoMemoryInfo);
        }
        ad->Release();
        ad = nullptr;
    }
    fac->Release();
}

extern "C" HRESULT WINAPI Hook_CreateDXGIFactory(REFIID r, void** f) {
    HRESULT hr = Real_CreateDXGIFactory(r, f);
    if (SUCCEEDED(hr) && f) PatchFactory(*f);
    return hr;
}

extern "C" HRESULT WINAPI Hook_CreateDXGIFactory1(REFIID r, void** f) {
    HRESULT hr = Real_CreateDXGIFactory1(r, f);
    if (SUCCEEDED(hr) && f) PatchFactory(*f);
    return hr;
}

extern "C" HRESULT WINAPI Hook_CreateDXGIFactory2(UINT fl, REFIID r, void** f) {
    HRESULT hr = Real_CreateDXGIFactory2(fl, r, f);
    if (SUCCEEDED(hr) && f) PatchFactory(*f);
    return hr;
}

BOOL APIENTRY DllMain(HMODULE hMod, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(hMod);
    LoadConfig(hMod);

    g_RealDxgi = LoadLibraryA("C:\\Windows\\System32\\dxgi.dll");
    if (!g_RealDxgi) return FALSE;

    Real_CreateDXGIFactory  = (decltype(&CreateDXGIFactory))GetProcAddress(g_RealDxgi, "CreateDXGIFactory");
    Real_CreateDXGIFactory1 = (decltype(&CreateDXGIFactory1))GetProcAddress(g_RealDxgi, "CreateDXGIFactory1");
    Real_CreateDXGIFactory2 = (decltype(&CreateDXGIFactory2))GetProcAddress(g_RealDxgi, "CreateDXGIFactory2");
    return TRUE;
}
