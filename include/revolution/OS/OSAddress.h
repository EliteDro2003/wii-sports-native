#ifndef RVL_SDK_OS_ADDRESS_H
#define RVL_SDK_OS_ADDRESS_H
#include <types.h>
#ifdef __cplusplus
extern "C" {
#endif

// OSPhysicalToCached, OSPhysicalToUncached and OSCachedToPhysical are left out on
// purpose. The PC has no such addresses. Code that needs a number with 32 bits for
// a pointer uses port/PortAddress.h.

#ifdef __cplusplus
}
#endif
#endif
