#include <nw4r/g3d.h>

#include <cstring>

namespace nw4r {
namespace g3d {
namespace detail {

void Copy32ByteBlocks(void* pDst, const void* pSrc, u32 size) {
    std::memcpy(pDst, pSrc, size / 32 * 32);
}

void ZeroMemory32ByteBlocks(void* pDst, u32 size) {
    std::memset(pDst, 0, size / 32 * 32);
}

} // namespace detail
} // namespace g3d
} // namespace nw4r
