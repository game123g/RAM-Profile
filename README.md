# RAM Profile

A lightweight pair of 64-bit DLL wrappers (`dxgi.dll` and `version.dll`) that set minimum video memory (VRAM) and system memory (RAM) amounts reported to Windows applications and games.

This project was made with assistance from Google Gemini.

---

## Installation

1. Place `dxgi.dll`, `dxgi.ini`, `version.dll`, and `version.ini` into your target application's root directory (in the same folder as the main application file).

### Linux (Wine and Proton)
Set Wine or Proton to load the local `dxgi.dll` and `version.dll` wrappers before falling back to the built-in libraries:

* **Wine:**
  ```bash
  WINEDLLOVERRIDES="dxgi,version=n,b" wine YourApplication.exe
  ```
* **Steam (Proton) Launch Options:**
  ```bash
  WINEDLLOVERRIDES="dxgi,version=n,b" %command%
  ```

---

## Configuration

### Video Memory (`dxgi.ini`)

```ini
[VRAM_Profile]
Reported_VRAM_MB=8192
```

| Key | Values | Description |
| :--- | :--- | :--- |
| `Reported_VRAM_MB` | Integer (in MB) | Minimum dedicated VRAM and local memory budget amount (e.g., `8192` for 8 GB). |

### System Memory (`version.ini`)

```ini
[RAM_Profile]
Reported_RAM_MB=16384
```

| Key | Values | Description |
| :--- | :--- | :--- |
| `Reported_RAM_MB` | Integer (in MB) | Minimum physical RAM amount (e.g., `16384` for 16 GB). |

---

## Technical Overview

1. **DXGI Video Memory Reporting (`dxgi.dll`)**
   * Wraps `CreateDXGIFactory`, `CreateDXGIFactory1`, and `CreateDXGIFactory2` and enumerates hardware adapters (`IDXGIAdapter1`) upon factory creation.
   * Grants write access to the COM virtual method table (vtable) slots for `IDXGIAdapter::GetDesc` (index `8`), `IDXGIAdapter1::GetDesc1` (index `10`), and `IDXGIAdapter3::QueryVideoMemoryInfo` (index `14`) to enforce the minimum `Reported_VRAM_MB` value.

2. **System Memory Reporting (`version.dll`)**
   * Parses the main application file's Import Address Table (IAT) at startup and redirects `kernel32.dll` imports for `GetPhysicallyInstalledSystemMemory`, `GlobalMemoryStatusEx`, and `GetProcAddress`.
   * Intercepts dynamic lookups through `GetProcAddress` so runtime-resolved memory queries also receive the minimum `Reported_RAM_MB` value.

---

## Building from Source (Arch Linux and MinGW-w64)

### 1. Install Dependency
```bash
sudo pacman -S mingw-w64-gcc
```

### 2. Compile `dxgi.dll` and `version.dll`
```bash
x86_64-w64-mingw32-g++ -shared -O2 -static -s dxgi_main.cpp dxgi.def -luuid -o dxgi.dll
x86_64-w64-mingw32-g++ -shared -O2 -static -s version_main.cpp version.def -o version.dll
```
