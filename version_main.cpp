#include <windows.h>
#include <cstring>

static ULONGLONG g_RamKB    = 0;
static ULONGLONG g_RamBytes = 0;

static decltype(&GetPhysicallyInstalledSystemMemory) Real_GetPhysicallyInstalledSystemMemory = nullptr;
static decltype(&GlobalMemoryStatusEx)               Real_GlobalMemoryStatusEx               = nullptr;
static decltype(&GetProcAddress)                     Real_GetProcAddress                     = nullptr;

void LoadConfig(HMODULE hMod) {
    char path[MAX_PATH] = { 0 };
    if (!GetModuleFileNameA(hMod, path, MAX_PATH)) return;
    char* slash = std::strrchr(path, '\\');
    if (!slash) return;
    std::strcpy(slash + 1, "version.ini");
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return;

    UINT ramMB = GetPrivateProfileIntA("RAM_Profile", "Reported_RAM_MB", 0, path);
    if (ramMB > 0) {
        g_RamKB    = static_cast<ULONGLONG>(ramMB) * 1024ULL;
        g_RamBytes = g_RamKB * 1024ULL;
    }
}

void PatchIAT(HMODULE hMod, const char* dll, const char* func, void* hook) {
    if (!hMod || !hook) return;
    auto* dos = reinterpret_cast<PIMAGE_DOS_HEADER>(hMod);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    auto* nt  = reinterpret_cast<PIMAGE_NT_HEADERS>(reinterpret_cast<BYTE*>(hMod) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return;

    for (auto* desc = reinterpret_cast<PIMAGE_IMPORT_DESCRIPTOR>(reinterpret_cast<BYTE*>(hMod) + dir.VirtualAddress); desc->Name; ++desc) {
        if (_stricmp(reinterpret_cast<const char*>(reinterpret_cast<BYTE*>(hMod) + desc->Name), dll) != 0) continue;
        auto* orig  = reinterpret_cast<PIMAGE_THUNK_DATA>(reinterpret_cast<BYTE*>(hMod) + desc->OriginalFirstThunk);
        auto* first = reinterpret_cast<PIMAGE_THUNK_DATA>(reinterpret_cast<BYTE*>(hMod) + desc->FirstThunk);
        for (; orig->u1.AddressOfData; ++orig, ++first) {
            if (IMAGE_SNAP_BY_ORDINAL(orig->u1.Ordinal)) continue;
            auto* name = reinterpret_cast<PIMAGE_IMPORT_BY_NAME>(reinterpret_cast<BYTE*>(hMod) + orig->u1.AddressOfData);
            if (std::strcmp(name->Name, func) == 0) {
                DWORD old;
                if (VirtualProtect(&first->u1.Function, sizeof(ULONG_PTR), PAGE_READWRITE, &old)) {
                    first->u1.Function = reinterpret_cast<ULONG_PTR>(hook);
                    VirtualProtect(&first->u1.Function, sizeof(ULONG_PTR), old, &old);
                }
                return;
            }
        }
    }
}

BOOL WINAPI H_GetPhysMem(PULONGLONG kb) {
    if (kb) { *kb = g_RamKB; return TRUE; }
    return Real_GetPhysicallyInstalledSystemMemory(kb);
}

BOOL WINAPI H_MemStatus(LPMEMORYSTATUSEX b) {
    BOOL ok = Real_GlobalMemoryStatusEx(b);
    if (ok && b && b->ullTotalPhys < g_RamBytes) {
        b->ullAvailPhys += (g_RamBytes - b->ullTotalPhys);
        b->ullTotalPhys = g_RamBytes;
    }
    return ok;
}

FARPROC WINAPI H_GetProc(HMODULE m, LPCSTR n) {
    if (reinterpret_cast<ULONG_PTR>(n) > 0xFFFF) {
        if (!std::strcmp(n, "GetPhysicallyInstalledSystemMemory")) return (FARPROC)&H_GetPhysMem;
        if (!std::strcmp(n, "GlobalMemoryStatusEx"))               return (FARPROC)&H_MemStatus;
    }
    return Real_GetProcAddress(m, n);
}

BOOL APIENTRY DllMain(HMODULE hMod, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(hMod);
    LoadConfig(hMod);
    if (!g_RamKB) return TRUE;

    HMODULE k32 = GetModuleHandleA("kernel32.dll"), exe = GetModuleHandleA(nullptr);
    Real_GetProcAddress                     = (decltype(&GetProcAddress))GetProcAddress(k32, "GetProcAddress");
    Real_GetPhysicallyInstalledSystemMemory = (decltype(&GetPhysicallyInstalledSystemMemory))GetProcAddress(k32, "GetPhysicallyInstalledSystemMemory");
    Real_GlobalMemoryStatusEx               = (decltype(&GlobalMemoryStatusEx))GetProcAddress(k32, "GlobalMemoryStatusEx");

    PatchIAT(exe, "kernel32.dll", "GetProcAddress",                     (void*)&H_GetProc);
    PatchIAT(exe, "kernel32.dll", "GetPhysicallyInstalledSystemMemory", (void*)&H_GetPhysMem);
    PatchIAT(exe, "kernel32.dll", "GlobalMemoryStatusEx",               (void*)&H_MemStatus);
    return TRUE;
}
