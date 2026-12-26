#ifndef RP_SPORTS_BOX_PUNCH_HIT_H
#define RP_SPORTS_BOX_PUNCH_HIT_H
#include <Pack/types_pack.h>

#include <nw4r/math.h>

//! @addtogroup rp_box
//! @{

// NOTE: No official symbols exist for these types. Every name is a guess.

// PORT: The targets of a punch read the RPBoxPunch itself. The original casts it
// to a second struct, whose places are only right on the Wii

/**
 * @brief Tells what a collider belongs to, see RPUtlCollider::mpUserData
 * @details Each collider makes its own one. The other side of a collision reads
 * it to decide what happens.
 */
struct RPBoxColliderInfo {
    enum EKind {
        EKind_Boxer, //!< Any part of a boxer, or its RPBoxAvoid
        EKind_Field, //!< Floor or wall, see RPBoxField
        EKind_Sandbag,
        EKind_Ball
    };

    int kind; // at 0x0
    //! Of the boxer, the sandbag or the ball. A leg does not set it
    u16 no; // at 0x4
    //! Boxer: ESidePart in RPBoxBoxer.cpp. Field: kind of its collider. A
    //! sandbag does not set it, so it stays 0
    u8 partKind;  // at 0x6
    u16 partNo;   // at 0x8, for a part with more than one collider
    void* pOwner; // at 0xC, part of the boxer, or the object
};

//! @}

#endif
