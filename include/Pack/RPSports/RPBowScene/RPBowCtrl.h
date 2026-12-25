#ifndef RP_SPORTS_BOW_CTRL_H
#define RP_SPORTS_BOW_CTRL_H
#include <Pack/types_pack.h>

#include <Pack/RPKernel/IRPSysHostIOSocket.h>

#include <nw4r/math.h>

// Forward declarations
class RPBowAccAnalyzer;
class RPBowLane;
class RPBowPlayer;
class RPBowSequenceActor;
class RPBowSoundObject;

//! @addtogroup rp_bow
//! @{

// NOTE: No official symbols exist for these types. Names are guesses. The
// offsets in the comments are those of the Wii. Do not rely on them.

/**
 * @brief Maps an input range onto an output range
 */
struct RPBowRangeMap {
    f32 inMin;  // at 0x0
    f32 inMax;  // at 0x4
    f32 outMin; // at 0x8
    f32 outMax; // at 0xC
};

/**
 * @brief Spin rate for the angle of the arm at the release, in degrees
 */
struct RPBowAngleMaps {
    RPBowRangeMap negative; // at 0x0, arm above the horizontal in front
    RPBowRangeMap positive; // at 0x10, arm below it or behind
};

/**
 * @brief The tuning values of the throw
 * @details RPBowCtrlInit sets them once. The offsets are those in the aim
 * state. This unit does not read the members with a field_ name.
 */
struct RPBowAimParam {
    // Launch angle of the ball, see CalcLaunchAngle
    f32 launchFrontScale; // at 0x4
    f32 launchOverAngle;  // at 0x8, in radians, arm past straight up
    f32 launchBackScale;  // at 0xC

    u8 _10[0x440];
    f32 field_0x450; // at 0x450

    // Aiming with the D-pad, per frame. Turns are in radians
    f32 moveStep;     // at 0x454
    f32 turnStep;     // at 0x458
    f32 zoomMoveStep; // at 0x45C
    f32 zoomTurnStep; // at 0x460

    f32 sensitivity; // at 0x464, for RPBowRemoteSetAccParam
    f32 maxAcc;      // at 0x468, in G, largest that counts on each axis
    f32 moveLimit;   // at 0x46C, default distance from the center
    f32 turnLimit;   // at 0x470, default, in radians
    f32 field_0x474; // at 0x474
    f32 minSpeed;    // at 0x478, in G. A slower swing drops the ball

    //! Spin for each G of speed that a straight throw may keep
    f32 straightSpinRatio; // at 0x47C

    // The push that gives the ball its spin
    nw4r::math::VEC3 spinOffset; // at 0x480, from the center, in ball radii
    nw4r::math::VEC3 spinPush;   // at 0x48C

    bool debugDraw;           // at 0x498
    bool isCurveByPad;        // at 0x499, debug setting of RPBowScene, not read
    f32 field_0x49C;          // at 0x49C
    f32 field_0x4A0;          // at 0x4A0
    f32 field_0x4A4;          // at 0x4A4
    f32 field_0x4A8;          // at 0x4A8
    int areaFrames;           // at 0x4AC, frames of the areas (debug view)
    f32 field_0x4B0;          // at 0x4B0
    RPBowAngleMaps angleMaps; // at 0x4B4
    f32 liftScale;            // at 0x4D4, for the vertical velocity
    int zoomOutDelay;         // at 0x4D8, frames after the zoom without a swing
    f32 straightSpinBlend;    // at 0x4DC, how much of the extra spin is lost
    f32 edgeMargin;           // at 0x4E0, see checkLane in RPBowCtrlUpdateAim
    f32 pinSideMargin;        // at 0x4E4, for passesLeftOfPin
};

/**
 * @brief The part of the aim state that is cleared before every throw
 */
struct RPBowAimWork {
    f32 startZ;          // at 0x4E8, Z of the player, set by the sequences
    f32 rotation;        // at 0x4EC, in radians, positive to the right
    f32 position;        // at 0x4F0, X of the player
    int turnMode;        // at 0x4F4, the D-pad turns (1) or moves (0)
    u8 isSwingStarted;   // at 0x4F8, B was pressed, no more aiming
    u8 isThrown;         // at 0x4F9
    u8 isMisthrown;      // at 0x4FA, thrown backward or dropped
    u8 isSpinSet;        // at 0x4FB
    u8 _4FC;
    u8 isStraightSet;    // at 0x4FD, the test for a straight throw is done
    bool isRightHanded;  // at 0x4FE
    u8 _4FF;
    f32 center;          // at 0x500, X of the middle of the lane
    int judge;           // at 0x504, only the debug view reads it, never set
    int passesLeftOfPin; // at 0x508, the ball's path is left of the front pin
    bool isZoomed;       // at 0x50C, aims with a closer view of the pins
    u8 _50D[0x3];
    int zoomOutFrame;    // at 0x510, frames since the zoomed aim ended
    u8 isAtLimit;        // at 0x514, the last move went past a limit
    u8 isAngleValid;     // at 0x515, the arm came forward in a usable range

    void SetPose(f32 pos, f32 rot) {
        position = pos;
        rotation = rot;
    }
    f32 GetPosition() const {
        return position;
    }
    f32 GetRotation() const {
        return rotation;
    }
    bool IsZoomed() const {
        return isZoomed;
    }
};

/**
 * @brief The aim and the throw of the current player
 * @details RPBowScene owns the only one. The game flows update it while a
 * player aims and throws.
 */
class RPBowAim : public IRPSysHostIOSocket {
public:
    RPBowAimParam param;           // at 0x4
    RPBowAimWork work;             // at 0x4E8
    RPBowAccAnalyzer* pSwing;      // at 0x518
    RPBowLane* pLane;              // at 0x51C
    RPBowPlayer* pPlayer;          // at 0x520
    void* pController;             // at 0x524
    RPBowSequenceActor* pSePlayer; // at 0x52C
    RPBowSoundObject* pSeObject;   // at 0x530
    f32 field_0x534;               // at 0x534, not read
};

extern "C" {
void RPBowCtrlInit(RPBowAim* pAim);
void RPBowCtrlReset(RPBowAim* pAim, void* pController, RPBowAccAnalyzer* pSwing,
                    RPBowLane* pLane, RPBowPlayer* pPlayer, f32 center,
                    bool isRightHanded);
void RPBowCtrlUpdateAim(RPBowAim* pAim, BOOL checkLane, f32 moveLimit,
                        f32 turnLimit);
void RPBowCtrlUpdateSwing(RPBowAim* pAim);
bool RPBowCtrlIsReady(RPBowAim* pAim);
void RPBowCtrlDrawDebug(RPBowAim* pAim);
void fn_80320EF8(RPBowAim* pAim); // Empty, purpose unknown
}

//! @}

#endif
