// Reads another program's memory: only of a program this app started, and only ever read.
#pragma once

#include <cstddef>
#include <cstdint>

namespace pv::platform {

// Where the program itself (its .exe) lies in the process's memory; 0 when it cannot be asked.
uint64_t program_base(void* process);
bool read_process(void* process, uint64_t address, void* out, size_t size);

} // namespace pv::platform
