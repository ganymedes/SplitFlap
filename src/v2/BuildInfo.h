#pragma once

#include <stdint.h>

// Set for every build by tools/build_info.py, which only recompiles BuildInfo.cpp.
namespace build {

// Random number, new for every build. Modules compare it to find out whether
// they run the same firmware as the master.
extern const uint32_t id;
extern const char* const git;   // `git describe --always --dirty` of the build
extern const char* const time;  // local build time, "YYYY-MM-DD HH:MM"

}  // namespace build
