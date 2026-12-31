#include <port/PortSideData.h>

#include <cstdio>
#include <cstdlib>
#include <mutex>

// A hash table with a lock. The key is the address of the place in the game
// data. It uses malloc and not operator new, see the header.

namespace {

// The memory of one place
struct Node {
    Node* pNext;
    std::uintptr_t place;
    size_t size;
    void* pData;
};

const u32 BUCKET_NUM = 1024;
// Game data has an alignment of at least 4
const u32 PLACE_SHIFT = 2;

Node* sBuckets[BUCKET_NUM];
std::mutex sMutex;

// Mixes the bits, because the places in a file often have even distances
u32 GetBucket(std::uintptr_t place) {
    const u32 key = static_cast<u32>(place >> PLACE_SHIFT);
    return (key ^ (key >> 10) ^ (key >> 20)) % BUCKET_NUM;
}

// Ends the program. The caller could not go on without the memory
void Fail(const char* pMsg) {
    std::fprintf(stderr, "PortSideData: %s\n", pMsg);
    std::abort();
}

} // namespace

void* PortSideDataGet(const void* pPlace, size_t size) {
    const std::uintptr_t place = reinterpret_cast<std::uintptr_t>(pPlace);
    const std::lock_guard<std::mutex> lock(sMutex);

    Node*& rpHead = sBuckets[GetBucket(place)];

    for (Node* pNode = rpHead; pNode != NULL; pNode = pNode->pNext) {
        if (pNode->place == place) {
            if (pNode->size != size) {
                Fail("a place was used with two sizes");
            }
            return pNode->pData;
        }
    }

    Node* pNode = static_cast<Node*>(std::calloc(1, sizeof(Node)));
    void* pData = std::calloc(1, size);
    if (pNode == NULL || pData == NULL) {
        Fail("out of memory");
    }

    pNode->pNext = rpHead;
    pNode->place = place;
    pNode->size = size;
    pNode->pData = pData;
    rpHead = pNode;

    return pData;
}

void PortSideDataFree(const void* pBase, size_t size) {
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(pBase);
    const std::lock_guard<std::mutex> lock(sMutex);

    for (u32 i = 0; i < BUCKET_NUM; i++) {
        Node** ppNode = &sBuckets[i];

        while (*ppNode != NULL) {
            Node* pNode = *ppNode;

            if (pNode->place >= base && pNode->place - base < size) {
                *ppNode = pNode->pNext;
                std::free(pNode->pData);
                std::free(pNode);
            } else {
                ppNode = &pNode->pNext;
            }
        }
    }
}
