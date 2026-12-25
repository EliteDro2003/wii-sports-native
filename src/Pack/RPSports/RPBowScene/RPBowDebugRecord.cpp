#include <Pack/RPSports/RPBowScene/RPBowDebugRecord.h>

RPBowBallHistoryEntry::RPBowBallHistoryEntry() {}

RPBowBallHistoryEntry::~RPBowBallHistoryEntry() {}

RPBowBallEvent::RPBowBallEvent() {}

/**
 * @brief Allocates the arrays: room for 8 contacts per entry and for 100
 * events
 *
 * @param count Number of entries. With 0, nothing is recorded
 */
void RPBowDebugRecord::allocate(u32 count) {
    maxCount = count;
    maxContacts = count * 8;

    if (count != 0) {
        maxEvents = 100;

        pEntries = new RPBowBallHistoryEntry[count];
        pContacts = new RPBowBallContact[maxContacts];
        pEvents = new RPBowBallEvent[maxEvents];
    } else {
        maxEvents = 0;
        pEntries = NULL;
        pContacts = NULL;
        pEvents = NULL;
    }
}

/**
 * @brief Starts a new recording from the beginning of the arrays
 */
void RPBowDebugRecord::reset() {
    currentIndex = 0;
    pActiveEntry = NULL;
    contactIndex = 0;
    eventIndex = 0;
}

/**
 * @brief Starts a new entry with the current state of the ball
 * @details Does nothing when the entries are full. The last entry then stays
 * the active one.
 */
void RPBowDebugRecord::recordState(const RPSportsUtlModelRigid* pBall) {
    if (pEntries == NULL) {
        return;
    }
    if (static_cast<s32>(currentIndex) >= static_cast<s32>(maxCount)) {
        return;
    }

    pActiveEntry = &pEntries[currentIndex++];
    pBall->SaveState(&pActiveEntry->ball);

    pActiveEntry->contactCount = 0;
    pActiveEntry->hasPinContact = 0;
}

/**
 * @brief Stores what a pin did to the ball in the active entry
 * @details A later pin in the same step replaces the values.
 *
 * @param pPosChange Change of the position
 * @param pVelocityChange Change of the velocity
 * @param pSpinChange Change of the spin
 */
void RPBowDebugRecord::setPinContact(nw4r::math::VEC3* pPosChange,
                                     nw4r::math::VEC3* pVelocityChange,
                                     nw4r::math::VEC3* pSpinChange) {
    float f0, f1, f2;
    if (!pActiveEntry) {
        return;
    }

    // MATCH: the temporaries and the repeated reads of pActiveEntry
    RPBowBallHistoryEntry* pTempEntry = pActiveEntry;

    f0 = pPosChange->x;
    f1 = pPosChange->y;
    pTempEntry->posChange.x = f0;
    f0 = pPosChange->z;
    pTempEntry->posChange.y = f1;
    f2 = pVelocityChange->x;
    pTempEntry->posChange.z = f0;
    f1 = pVelocityChange->y;

    pTempEntry = pActiveEntry;

    f0 = pVelocityChange->z;
    pTempEntry->velocityChange.x = f2;
    f2 = pSpinChange->x;
    pTempEntry->velocityChange.y = f1;
    f1 = pSpinChange->y;
    pTempEntry->velocityChange.z = f0;
    f0 = pSpinChange->z;

    pTempEntry = pActiveEntry;

    pTempEntry->spinChange.x = f2;
    pTempEntry->spinChange.y = f1;
    pTempEntry->spinChange.z = f0;

    pActiveEntry->hasPinContact = 1;
}

/**
 * @brief Adds the contacts of the ball to the active entry
 * @details Contacts that do not fit in the array are dropped, but the entry
 * still counts them.
 */
void RPBowDebugRecord::addContacts(RPBowBallContact* pSrcArr, int count) {
    if (!pActiveEntry) return;

    pActiveEntry->firstContact = contactIndex;
    pActiveEntry->contactCount = count;

    for (int i = 0; i < count; i++) {
        if ((int)contactIndex < (int)maxContacts) {
            pContacts[contactIndex] = *pSrcArr;
            contactIndex++;
        }
        pSrcArr++;
    }
}

/**
 * @brief Adds an event, unless the array is full
 *
 * @param type ERPBowBallEvent
 * @param pVec1 Depends on the type
 * @param pVec2 Depends on the type
 */
void RPBowDebugRecord::addEvent(u8 type, nw4r::math::VEC3* pVec1,
                                nw4r::math::VEC3* pVec2) {
    float new_var;
    if (pEvents && (int)eventIndex < (int)maxEvents) {

        RPBowBallEvent* pTarget = &pEvents[eventIndex++];

        f32 v1x = pVec1->x;
        pTarget->type = type;

        // MATCH: goes through new_var
        new_var = pVec1->y;
        f32 v1y = new_var;
        pTarget->vec1.x = v1x;

        f32 v1z = pVec1->z;
        pTarget->vec1.y = v1y;

        f32 v2x = pVec2->x;
        pTarget->vec1.z = v1z;

        f32 v2y = pVec2->y;
        pTarget->vec2.x = v2x;

        f32 v2z = pVec2->z;
        pTarget->vec2.y = v2y;

        pTarget->vec2.z = v2z;

        pTarget->entryIndex = currentIndex;
    }
}

/**
 * @brief Reads the 2 button of the first controller and does nothing with it
 * @details Only when the recorder has entries. Probably a debug command whose
 * body is not in the released game.
 */
void PollDebugRecordButton(RPBowDebugRecord* pRecord) {
    if (pRecord->pEntries != NULL) {
        if (EGG::CoreControllerMgr::instance()
                ->getNthController(0)
                ->downTrigger(EGG::cCORE_BUTTON_2)) {
            return;
        }
    }
}
