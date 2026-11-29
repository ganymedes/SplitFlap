#include "BuildInfo.h"

// tools/build_info.py defines these for this file only.
#ifndef SF_BUILD_ID
#define SF_BUILD_ID 0u
#endif
#ifndef SF_GIT
#define SF_GIT "unknown"
#endif
#ifndef SF_BUILD_TIME
#define SF_BUILD_TIME "unknown"
#endif

namespace build {

const uint32_t id = SF_BUILD_ID;
const char* const git = SF_GIT;
const char* const time = SF_BUILD_TIME;

}  // namespace build
