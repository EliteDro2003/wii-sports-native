#ifndef RP_SPORTS_BOW_LANE_COLLISION_H
#define RP_SPORTS_BOW_LANE_COLLISION_H
#include <Pack/types_pack.h>

#include <Pack/RPSports/RPBowScene/RPBowDebugRecord.h>
#include <Pack/RPSports/RPBowScene/RPBowLane.h>
#include <Pack/RPSports/RPBowScene/RPBowPhysics.h>
#include <Pack/RPUtility/RPSportsUtlModelRigid.h>

// Types and helpers that the collision tests of the Bowling lanes share: the
// normal lane (RPBowCollisionLane.cpp), Power Throws and Spin Control.

//! @addtogroup rp_bow
//! @{

/**
 * @brief One contact of a sphere with the lane, a wall or an obstacle
 */
struct RPBowLaneHit {
    // Each triangle of the lane's collision mesh has a type. The code adds
    // contacts of the types 2, 6 and 9. The names of 2 and 5 are guesses.
    enum EType {
        EType_Boards = 0,
        EType_Gutter = 1,
        EType_Wall = 2, //!< Walls beside the pins, walls of Power Throws
        EType_BackWall = 3,
        EType_PitFloor = 5,  //!< The floor behind the lane
        EType_BackSlope = 6, //!< gBackSlopes
        EType_Obstacle = 9,  //!< RPBowLaneChallenge
    };

    nw4r::math::VEC3 normal; // at 0x0
    f32 depth;               // at 0xC
    int type;                // at 0x10 (EType)
    nw4r::math::VEC3 pos;    // at 0x14
};

/**
 * @brief The result of the sphere test against one triangle, from a mesh or
 * from RPBowKColTestTriangle
 */
struct RPBowWallContact {
    nw4r::math::VEC3 pos;    // at 0x0 (a corner of the triangle)
    nw4r::math::VEC3 normal; // at 0xC
    f32 depth;               // at 0x18
    u16 attribute;           // at 0x1C
    RPUtlKclPrism* pPrism;   // at 0x20 (only set for a mesh)
};

// The thickness of the lane's collision mesh: how deep below a triangle a
// sphere still touches it. The tests of the pins and of the ball set their own
#define MESH_THICKNESS(pMesh) ((pMesh)->pKcl->thickness)

// These macros work in the member functions of a lane
#define LANE_BALL pBall
#define BALL_POS static_cast<EGG::Vector3f&>(LANE_BALL->GetPos())
#define BALL_VEL static_cast<EGG::Vector3f&>(LANE_BALL->GetVelocity())

// RPBowCollisionLane.cpp
bool CheckBallLaneIntersection(f32* pPos, f32 radius);

extern "C" {
// RPBowSound.cpp: a pin hits another pin
void RPBowSoundStartPinPin(void* pSound, int isSideLane, f32 strength,
                           f32 pitch);

// RPBowRigid.cpp: pushes a body, moves it, and changes its velocity
void RPBowRigidPush(PhysicsBody* pBody, const nw4r::math::VEC3& rPoint,
                    const nw4r::math::VEC3& rForce, f32 scale, int linear,
                    int angular);
void RPBowRigidAddMove(PhysicsBody* pBody,
                       const nw4r::math::VEC3& rPoint);
void RPBowRigidAddVelocity(PhysicsBody* pBody,
                           const nw4r::math::VEC3& rPoint);

// RPBowPin.cpp: gets one of the pin's eight collision spheres
void RPBowPinGetSphere(PinPhysicsBody* pBody, int idx, nw4r::math::VEC3* pVec1,
                       f32* pValue, nw4r::math::VEC3* pVec2);

// RPBowLane.cpp
bool RPBowLaneIsMinSpeedZone(void* pLane, const nw4r::math::VEC3* pPos,
                             const BowlingPhysicsData* pData);

// RPBowSound.cpp: two that play any sound, the rolling ball, the back wall, and
// a pin that hits the lane
void RPBowSoundStartFalloff(void* pSound, u32 id, int num, f32 strength);
void RPBowSoundStart(void* pSound, u32 id, int isSideLane, f32 strength);
void RPBowSoundHoldRoll(void* pSound, u32 id, int isSideLane, f32 strength);
void RPBowSoundStartBallWall(void* pSound, int isSideLane, f32 strength);
void RPBowSoundStartPinFloor(void* pSound, int isSideLane, f32 strength);

// RPBowKColManager.cpp: the contacts of a sphere with the mesh of the Power
// Throws lane, and with the mesh of the other lanes
int RPBowKColManagerCheckPowerThrows(LaneBvhData* pBvhData, RPBowLaneHit* pOut,
                                     int maxHits, const nw4r::math::VEC3* pPos,
                                     f32 radius, f32 width);
int RPBowKColManagerCheckLane(LaneBvhData* pBvhData, RPBowLaneHit* pOut,
                              int maxHits, const nw4r::math::VEC3* pPos,
                              BOOL useBackWall, BOOL isWide, f32 radius);

// RPBowKCol.cpp: tests a sphere against one triangle
BOOL RPBowKColTestTriangle(RPBowWallContact* pHit, const nw4r::math::VEC3* pPos,
                           const nw4r::math::VEC3* pVertex,
                           const nw4r::math::VEC3* pFace,
                           const nw4r::math::VEC3* pEdge0,
                           const nw4r::math::VEC3* pEdge2,
                           const nw4r::math::VEC3* pEdge1, f32 radius,
                           f32 height);
}

static inline f32 GetBallRadius(const RPSportsUtlModelRigid* pBall) {
    return pBall->GetParam().radius;
}

// MATCH: Vector3f with a conversion from VEC3 that copies one component after
// the other. The constructor of Vector3f copies whole words.
struct RPBowVector : public EGG::Vector3f {
    RPBowVector(const nw4r::math::VEC3& rVec)
        : EGG::Vector3f(rVec.x, rVec.y, rVec.z) {}
};

// MATCH: VEC3 with an assignment that copies one component after the other
struct RPBowPoint : public nw4r::math::VEC3 {
    RPBowPoint& operator=(const nw4r::math::VEC3& rVec) {
        x = rVec.x;
        y = rVec.y;
        z = rVec.z;
        return *this;
    }
};

static inline PinSphere* GetPinVecs(PinPhysicsBody* pPin) {
    return pPin->spheres;
}

static inline void SetContactPlane(RPBowBallContact* pContact,
                                   const nw4r::math::VEC3& rNormal,
                                   f32 depth) {
    pContact->normal.x = rNormal.x;
    pContact->normal.y = rNormal.y;
    pContact->normal.z = rNormal.z;
    pContact->depth = depth;
}

/**
 * @brief Gets the position of the ball
 */
static inline nw4r::math::VEC3 GetThrowPos(const ThrowContext* pThrow) {
    return nw4r::math::VEC3(pThrow->ballMtx._03, pThrow->ballMtx._13,
                            pThrow->ballMtx._23);
}

//! @}

#endif
