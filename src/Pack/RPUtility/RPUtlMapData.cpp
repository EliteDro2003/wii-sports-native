#include <Pack/RPUtility.h>
#include <Pack/RPUtility/RPUtlMapData.h>

#include <port/PortEndian.h>

// NOTE: No official symbols exist for this translation unit. Names are guesses.

/**
 * @brief Creates a view of a map file
 *
 * @param pData Map file, which must stay in memory
 * @param group Object group to view
 * @param pHeap Heap for the view
 */
RPUtlMapData* RPUtlMapData::Create(void* pData, u16 group, EGG::Heap* pHeap) {
    // PORT: The numbers of the file have the byte order of the Wii
    PortEndianMap(pData);
    return new (pHeap, 4) RPUtlMapData(pData, group);
}

/**
 * @brief Gets the number of objects in the view
 */
u16 RPUtlMapData::GetObjectNum() const {
    const Object* pObjects = GetObjects();
    u16 num = 0;

    for (u16 i = 0; i < mpHeader->objectNum; i++) {
        if (pObjects[i].IsInGroup(mGroup)) {
            num++;
        }
    }

    return num;
}

/**
 * @brief Gets an object of the view by index
 *
 * @param idx Index among the objects of the view
 * @return NULL if the index is too high
 */
RPUtlMapData::Object* RPUtlMapData::GetObject(u16 idx) const {
    Object* pObjects = GetObjects();
    Object* pResult = NULL;
    u16 found = 0;

    for (u16 i = 0; i < mpHeader->objectNum; i++) {
        if (pObjects[i].IsInGroup(mGroup)) {
            if (found == idx) {
                pResult = &pObjects[i];
                break;
            }

            found++;
        }
    }

    return pResult;
}
