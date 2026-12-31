#include <port/PortAddress.h>

#include <cstdio>
#include <cstdlib>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// Numbers of 32 bits in place of pointers, see the header. Each block of memory
// that is registered gets a range of numbers of its own. Number 0 stands for
// NULL, and the numbers end at 0x80000000, so the highest bit stays free.

// Start of the program in memory, made by the linker
extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace {

// One block of memory, and the number of its first byte
struct Block {
    std::uintptr_t base;
    u32 size;
    u32 address;
};

const u32 BLOCK_MAX = 16;
const u32 ADDRESS_END = 0x80000000;

Block sBlocks[BLOCK_MAX];
u32 sBlockNum = 0;
// Not 0, which stands for NULL
u32 sNextAddress = 32;

// Without the right address nothing can go on, so this ends the program
void Fail(const char* pMsg, unsigned long long value) {
    std::fprintf(stderr, "PortAddress: %s (0x%llx)\n", pMsg, value);
    std::abort();
}

} // namespace

void PortAddressRegister(const void* pBase, size_t size) {
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(pBase);
    const u32 address = sNextAddress + static_cast<u32>(base % 32);

    if (pBase == NULL || size == 0) {
        Fail("no memory to register", size);
    }
    if (sBlockNum == BLOCK_MAX) {
        Fail("too many blocks", sBlockNum);
    }
    // The end of the block needs an address too, and the next block starts at a
    // multiple of 32
    if (size >= ADDRESS_END ||
        static_cast<u64>(address) + size + 32 > ADDRESS_END) {
        Fail("not enough addresses for a block of this size", size);
    }

    Block& rBlock = sBlocks[sBlockNum++];
    rBlock.base = base;
    rBlock.size = static_cast<u32>(size);
    rBlock.address = address;

    // At least one unused address, so that the end belongs to one block only
    sNextAddress = (address + rBlock.size + 32) / 32 * 32;
}

void PortAddressRegisterProgram() {
    const u8* pBase = reinterpret_cast<const u8*>(&__ImageBase);
    const IMAGE_NT_HEADERS* pHeaders =
        reinterpret_cast<const IMAGE_NT_HEADERS*>(pBase + __ImageBase.e_lfanew);
    PortAddressRegister(pBase, pHeaders->OptionalHeader.SizeOfImage);
}

u32 PortAddressFromPointer(const void* pPtr) {
    if (pPtr == NULL) {
        return 0;
    }

    const std::uintptr_t ptr = reinterpret_cast<std::uintptr_t>(pPtr);
    const Block* pEnd = NULL;

    for (u32 i = 0; i < sBlockNum; i++) {
        const Block& rBlock = sBlocks[i];

        if (ptr >= rBlock.base && ptr - rBlock.base < rBlock.size) {
            return rBlock.address + static_cast<u32>(ptr - rBlock.base);
        }
        if (ptr - rBlock.base == rBlock.size) {
            pEnd = &rBlock;
        }
    }

    // The end of a block, if no other block starts there
    if (pEnd != NULL) {
        return pEnd->address + pEnd->size;
    }

    Fail("pointer outside of the registered memory", ptr);
    return 0;
}

void* PortPointerFromAddress(u32 address) {
    if (address == 0) {
        return NULL;
    }

    for (u32 i = 0; i < sBlockNum; i++) {
        const Block& rBlock = sBlocks[i];

        if (address >= rBlock.address &&
            address - rBlock.address <= rBlock.size) {
            return reinterpret_cast<void*>(rBlock.base +
                                           (address - rBlock.address));
        }
    }

    Fail("address without memory", address);
    return NULL;
}
