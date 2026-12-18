#pragma once

// CMake/CI supply these strings. Direct source builds stay identifiable without
// pretending that an untracked local build is a tested GitHub artifact.
#ifndef MIRROR_VERSION
#define MIRROR_VERSION "development"
#endif
#ifndef MIRROR_BUILD_ID
#define MIRROR_BUILD_ID "local"
#endif
#ifndef MIRROR_SOURCE_REVISION
#define MIRROR_SOURCE_REVISION "uncommitted"
#endif

namespace MirrorBuildInfo
{
inline constexpr const char* version = MIRROR_VERSION;
inline constexpr const char* build = MIRROR_BUILD_ID;
inline constexpr const char* revision = MIRROR_SOURCE_REVISION;
}
