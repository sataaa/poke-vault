#include "ProcessMemory.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <psapi.h>

namespace pv::platform {

uint64_t program_base(void* process) {
    HMODULE first = NULL; // the program is always the first module
    DWORD needed = 0;
    if (!K32EnumProcessModules((HANDLE)process, &first, sizeof first, &needed) || needed < sizeof first) return 0;
    return (uint64_t)(uintptr_t)first;
}

bool read_process(void* process, uint64_t address, void* out, size_t size) {
    SIZE_T got = 0;
    return address >= 0x10000 && ReadProcessMemory((HANDLE)process, (const void*)(uintptr_t)address, out, size, &got) && got == size;
}

} // namespace pv::platform
