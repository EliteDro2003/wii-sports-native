#include <nw4r/g3d.h>

#include <algorithm>

namespace nw4r {
namespace g3d {

/******************************************************************************
 *
 * Matrix functions
 *
 * Plain versions of the paired-single assembly of the Wii
 *
 ******************************************************************************/
namespace {

/**
 * @brief Values that both functions below take from the matrix of the parent
 */
struct ParentAxis {
    f32 c10, c11, c12; // cofactors of the second row, divided by det
    f32 odd;           // see GetModelLocalAxisY3
};

/**
 * @return Whether the matrix has an inverse
 */
inline bool GetParentAxis(ParentAxis* pAxis, const math::MTX34& rParent) {
    f32 a = rParent._00, b = rParent._01, c = rParent._02;
    f32 d = rParent._10, e = rParent._11, f = rParent._12;
    f32 g = rParent._20, h = rParent._21, i = rParent._22;

    f32 c00 = e * i - h * f;
    f32 c10 = h * c - b * i;
    f32 c20 = b * f - e * c;

    f32 det = a * c00 + d * c10 + g * c20;
    if (det == 0.0f) {
        return false;
    }

    f32 inv = math::FInv(det);
    pAxis->c10 = c10 * inv;
    pAxis->c11 = (i * a - c * g) * inv;
    pAxis->c12 = (b * g - a * h) * inv;
    pAxis->odd = (c - i) * inv;
    return true;
}

/**
 * @brief Gets the Y axis of a model relative to its parent, without Z
 */
void GetModelLocalAxisY2(math::VEC3* pVec, const math::MTX34* pModelMtx,
                         const math::MTX34* pParentModelMtx) {
    ParentAxis axis;
    pVec->z = 0.0f;

    if (!GetParentAxis(&axis, *pParentModelMtx)) {
        pVec->x = pVec->y = 0.0f;
        return;
    }

    const math::MTX34& rM = *pModelMtx;
    pVec->x = rM._00 * axis.c10 + rM._01 * axis.c11 + rM._02 * axis.c12;
    pVec->y = rM._10 * axis.c10 + rM._11 * axis.c11 + rM._12 * axis.c12;
}

/**
 * @brief Gets the Y axis of a model relative to its parent
 */
void GetModelLocalAxisY3(math::VEC3* pVec, const math::MTX34* pModelMtx,
                         const math::MTX34* pParentModelMtx) {
    ParentAxis axis;

    if (!GetParentAxis(&axis, *pParentModelMtx)) {
        pVec->x = pVec->y = pVec->z = 0.0f;
        return;
    }

    const math::MTX34& rM = *pModelMtx;
    pVec->x = rM._00 * axis.c10 + rM._01 * axis.c11 + rM._02 * axis.c12;
    pVec->y = rM._10 * axis.c10 + rM._11 * axis.c11 + rM._12 * axis.c12;

    //! @bug Z should use c10 and c11 like the other two. The original uses the
    //! wrong register for them (f9 in place of f11). Kept, so that billboards
    //! look the same.
    pVec->z = rM._20 * axis.c12 + rM._21 * axis.odd + rM._22 * axis.c12;
}

/**
 * @brief Sets the 3x3 part of a matrix from three axes and their scales
 */
inline void SetMdlViewMtxSR(math::MTX34* pViewPos, const math::VEC3& rRX,
                            const math::VEC3& rRY, const math::VEC3& rRZ,
                            f32 sx, f32 sy, f32 sz) {
    pViewPos->_00 = rRX.x * sx;
    pViewPos->_01 = rRY.x * sy;
    pViewPos->_02 = rRZ.x * sz;

    pViewPos->_10 = rRX.y * sx;
    pViewPos->_11 = rRY.y * sy;
    pViewPos->_12 = rRZ.y * sz;

    pViewPos->_20 = rRX.z * sx;
    pViewPos->_21 = rRY.z * sy;
    pViewPos->_22 = rRZ.z * sz;
}

/**
 * @brief The same for a rotation around Z, from the X and Y of its Y axis
 */
inline void SetMdlViewMtxSR(math::MTX34* pViewPos, const math::VEC3& rRY,
                            f32 sx, f32 sy, f32 sz) {
    pViewPos->_00 = rRY.y * sx;
    pViewPos->_01 = rRY.x * sy;
    pViewPos->_02 = 0.0f;

    pViewPos->_10 = -rRY.x * sx;
    pViewPos->_11 = rRY.y * sy;
    pViewPos->_12 = 0.0f;

    pViewPos->_20 = 0.0f;
    pViewPos->_21 = 0.0f;
    pViewPos->_22 = sz;
}

inline void SetMdlViewMtxSR(math::MTX34* pViewPos, const math::VEC3& rRY,
                            f32 s) {
    SetMdlViewMtxSR(pViewPos, rRY, s, s, s);
}

} // namespace

/******************************************************************************
 *
 * Billboard implementation
 *
 ******************************************************************************/
namespace {

inline f32 GetMtx34Scale(const math::MTX34& rMtx, int col) {
    return math::FSqrt(rMtx.m[0][col] * rMtx.m[0][col] +
                       rMtx.m[1][col] * rMtx.m[1][col] +
                       rMtx.m[2][col] * rMtx.m[2][col]);
}

void Calc_BILLBOARD_STD(math::MTX34* pViewPos,
                        const math::MTX34* pModelMtxArray, bool uniformScale,
                        const math::MTX34* pViewMtx, const ResMdl mdl,
                        const u32 id) {

#pragma unused(pViewMtx)
#pragma unused(mdl)

    math::VEC3 vy(pViewPos->_01, pViewPos->_11, 0.0f);
    math::VEC3Normalize(&vy, &vy);

    if (uniformScale) {
        f32 s = GetMtx34Scale(pModelMtxArray[id], 0);
        SetMdlViewMtxSR(pViewPos, vy, s);
    } else {
        f32 sx = GetMtx34Scale(pModelMtxArray[id], 0);
        f32 sy = GetMtx34Scale(pModelMtxArray[id], 1);
        f32 sz = GetMtx34Scale(pModelMtxArray[id], 2);
        SetMdlViewMtxSR(pViewPos, vy, sx, sy, sz);
    }
}

void Calc_BILLBOARD_PERSP_STD(math::MTX34* pViewPos,
                              const math::MTX34* pModelMtxArray,
                              bool uniformScale, const math::MTX34* pViewMtx,
                              const ResMdl mdl, const u32 id) {

#pragma unused(pViewMtx)
#pragma unused(mdl)

    math::VEC3 vx;
    math::VEC3 vy(pViewPos->_01, pViewPos->_11, pViewPos->_21);
    math::VEC3 vz(-pViewPos->_03, -pViewPos->_13, -pViewPos->_23);

    math::VEC3Normalize(&vz, &vz);
    math::VEC3Cross(&vx, &vy, &vz);

    math::VEC3Normalize(&vx, &vx);
    math::VEC3Cross(&vy, &vz, &vx);

    if (uniformScale) {
        f32 s = GetMtx34Scale(pModelMtxArray[id], 0);
        SetMdlViewMtxSR(pViewPos, vx, vy, vz, s, s, s);
    } else {
        f32 sx = GetMtx34Scale(pModelMtxArray[id], 0);
        f32 sy = GetMtx34Scale(pModelMtxArray[id], 1);
        f32 sz = GetMtx34Scale(pModelMtxArray[id], 2);
        SetMdlViewMtxSR(pViewPos, vx, vy, vz, sx, sy, sz);
    }
}

void Calc_BILLBOARD_ROT(math::MTX34* pViewPos,
                        const math::MTX34* pModelMtxArray, bool uniformScale,
                        const math::MTX34* pViewMtx, const ResMdl mdl,
                        const u32 id) {

#pragma unused(pViewMtx)

    math::VEC3 vy;

    int nodeID = mdl.GetResMdlInfo().GetNodeIDFromMtxID(id);

    if (nodeID >= 0) {
        ResNode node = mdl.GetResNode(nodeID);
        ResNode parent = node.GetParentNode();

        if (parent.IsValid()) {
            u32 parentMtxID = parent.GetMtxID();
            GetModelLocalAxisY2(&vy, &pModelMtxArray[id],
                                &pModelMtxArray[parentMtxID]);
        } else {
            vy.x = pModelMtxArray[id]._01;
            vy.y = pModelMtxArray[id]._11;
            vy.z = 0.0f;
        }
    } else {
        vy.x = pModelMtxArray[id]._01;
        vy.y = pModelMtxArray[id]._11;
        vy.z = 0.0f;
    }

    math::VEC3Normalize(&vy, &vy);

    if (uniformScale) {
        f32 s = GetMtx34Scale(pModelMtxArray[id], 0);
        SetMdlViewMtxSR(pViewPos, vy, s);
    } else {
        f32 sx = GetMtx34Scale(pModelMtxArray[id], 0);
        f32 sy = GetMtx34Scale(pModelMtxArray[id], 1);
        f32 sz = GetMtx34Scale(pModelMtxArray[id], 2);
        SetMdlViewMtxSR(pViewPos, vy, sx, sy, sz);
    }
}

void Calc_BILLBOARD_PERSP_ROT(math::MTX34* pViewPos,
                              const math::MTX34* pModelMtxArray,
                              bool uniformScale, const math::MTX34* pViewMtx,
                              const ResMdl mdl, const u32 id) {

#pragma unused(pViewMtx)

    math::VEC3 vx;
    math::VEC3 vy;
    math::VEC3 vz(-pViewPos->_03, -pViewPos->_13, -pViewPos->_23);

    int nodeID = mdl.GetResMdlInfo().GetNodeIDFromMtxID(id);

    if (nodeID >= 0) {
        ResNode node = mdl.GetResNode(nodeID);
        ResNode parent = node.GetParentNode();

        if (parent.IsValid()) {
            u32 parentMtxID = parent.GetMtxID();
            GetModelLocalAxisY3(&vy, &pModelMtxArray[id],
                                &pModelMtxArray[parentMtxID]);
        } else {
            vy.x = pModelMtxArray[id]._01;
            vy.y = pModelMtxArray[id]._11;
            vy.z = pModelMtxArray[id]._21;
        }
    } else {
        vy.x = pModelMtxArray[id]._01;
        vy.y = pModelMtxArray[id]._11;
        vy.z = pModelMtxArray[id]._21;
    }

    math::VEC3Normalize(&vz, &vz);
    math::VEC3Cross(&vx, &vy, &vz);

    math::VEC3Normalize(&vx, &vx);
    math::VEC3Cross(&vy, &vz, &vx);

    if (uniformScale) {
        f32 s = GetMtx34Scale(pModelMtxArray[id], 0);
        SetMdlViewMtxSR(pViewPos, vx, vy, vz, s, s, s);
    } else {
        f32 sx = GetMtx34Scale(pModelMtxArray[id], 0);
        f32 sy = GetMtx34Scale(pModelMtxArray[id], 1);
        f32 sz = GetMtx34Scale(pModelMtxArray[id], 2);
        SetMdlViewMtxSR(pViewPos, vx, vy, vz, sx, sy, sz);
    }
}

void Calc_BILLBOARD_Y(math::MTX34* pViewPos, const math::MTX34* pModelMtxArray,
                      bool uniformScale, const math::MTX34* pViewMtx,
                      const ResMdl mdl, const u32 id) {

#pragma unused(pViewMtx)
#pragma unused(mdl)

    math::VEC3 vz;
    math::VEC3 vy(pViewPos->_01, pViewPos->_11, pViewPos->_21);
    math::VEC3 vx(vy.y, -vy.x, 0.0f);

    f32 sy = GetMtx34Scale(pModelMtxArray[id], 1);
    f32 invSY = math::FInv(sy);

    vy *= invSY;

    math::VEC3Normalize(&vx, &vx);
    math::VEC3Cross(&vz, &vx, &vy);

    if (uniformScale) {
        SetMdlViewMtxSR(pViewPos, vx, vy, vz, sy, sy, sy);
    } else {
        f32 sx = GetMtx34Scale(pModelMtxArray[id], 0);
        f32 sz = GetMtx34Scale(pModelMtxArray[id], 2);
        SetMdlViewMtxSR(pViewPos, vx, vy, vz, sx, sy, sz);
    }
}

void Calc_BILLBOARD_PERSP_Y(math::MTX34* pViewPos,
                            const math::MTX34* pModelMtxArray,
                            bool uniformScale, const math::MTX34* pViewMtx,
                            const ResMdl mdl, const u32 id) {

#pragma unused(pViewMtx)
#pragma unused(mdl)

    math::VEC3 vx;
    math::VEC3 vy(pViewPos->_01, pViewPos->_11, pViewPos->_21);
    math::VEC3 vz(-pViewPos->_03, -pViewPos->_13, -pViewPos->_23);

    f32 sy = GetMtx34Scale(pModelMtxArray[id], 1);
    f32 invSY = math::FInv(sy);

    vy *= invSY;
    math::VEC3Cross(&vx, &vy, &vz);

    math::VEC3Normalize(&vx, &vx);
    math::VEC3Cross(&vz, &vx, &vy);

    if (uniformScale) {
        SetMdlViewMtxSR(pViewPos, vx, vy, vz, sy, sy, sy);
    } else {
        f32 sx = GetMtx34Scale(pModelMtxArray[id], 0);
        f32 sz = GetMtx34Scale(pModelMtxArray[id], 2);
        SetMdlViewMtxSR(pViewPos, vx, vy, vz, sx, sy, sz);
    }
}

typedef void (*BillBoardFunc)(math::MTX34* pViewPos,
                              const math::MTX34* pModelMtxArray,
                              bool uniformScale, const math::MTX34* pViewMtx,
                              const ResMdl mdl, const u32 id);

const BillBoardFunc bbFunc[ResNodeData::NUM_BILLBOARD] = {
    NULL, // BILLBOARD_OFF is ignored

    Calc_BILLBOARD_STD,       //
    Calc_BILLBOARD_PERSP_STD, //

    Calc_BILLBOARD_ROT,       //
    Calc_BILLBOARD_PERSP_ROT, //

    Calc_BILLBOARD_Y,      //
    Calc_BILLBOARD_PERSP_Y //
};

} // namespace

/******************************************************************************
 *
 * CalcView
 *
 ******************************************************************************/
void CalcView(math::MTX34* pViewPosArray, math::MTX33* pViewNrmArray,
              const math::MTX34* pModelMtxArray,
              const u32* pModelMtxAttribArray, u32 numMtx,
              const math::MTX34* pViewMtx, const ResMdl mdl,
              math::MTX34* pViewTexMtxArray) {

    if (numMtx <= 0) {
        return;
    }

    math::MTX34* pVArray;
    math::MTX33* pNArray;
    math::MTX34* pCurTArray;

    u32 sizeVArray = align32(numMtx * sizeof(math::MTX34));
    u32 sizeNArray = align32(numMtx * sizeof(math::MTX33));
    u32 sizeTArray = align32(numMtx * sizeof(math::MTX34));

    pVArray = pViewPosArray;

    if (numMtx > 1) {
        math::MTX34MultArray(pVArray, pViewMtx, pModelMtxArray, numMtx);
    } else {
        math::MTX34Mult(pVArray, pViewMtx, pModelMtxArray);
    }

    math::MTX34* pBbMtxArray = detail::workmem::GetBillboardMtxTemporary();

    for (u32 i = 0; i < numMtx; i++) {
        u32 attr = pModelMtxAttribArray[i];

        ResNodeData::Billboard bbType =
            detail::WorldMtxAttr::GetBillboard(attr);

        if (bbType != ResNodeData::BILLBOARD_OFF) {
            math::MTX34& rVMtx = pVArray[i];

            bbFunc[bbType](&rVMtx, pModelMtxArray,
                           detail::WorldMtxAttr::IsAllScaleUniform(attr),
                           pViewMtx, mdl, i);

            s32 nodeID = mdl.GetResMdlInfo().GetNodeIDFromMtxID(i);
            ResNode node = mdl.GetResNode(static_cast<u32>(nodeID));

            if (node.IsValid() && node.GetChildNode().IsValid()) {
                math::MTX34 invWorld;

                u32 ret = math::MTX34Inv(&invWorld, &pModelMtxArray[i]);
                if (ret == TRUE) {
                    math::MTX34Mult(&pBbMtxArray[i], &pVArray[i], &invWorld);
                } else {
                    math::MTX34Identity(&pBbMtxArray[i]);
                }
            }
        } else {
            s32 nodeID = mdl.GetResMdlInfo().GetNodeIDFromMtxID(i);
            if (nodeID < 0) {
                continue;
            }

            ResNode node = mdl.GetResNode(static_cast<u32>(nodeID));
            if (!node.IsValid()) {
                continue;
            }

            if (!(node.ref().flags & ResNodeData::FLAG_BILLBOARD_PARENT)) {
                continue;
            }

            u32 bbMtxID = mdl.GetResNode(node.ref().bbref_nodeid).GetMtxID();

            math::MTX34Mult(&pVArray[i], &pBbMtxArray[bbMtxID],
                            &pModelMtxArray[i]);
        }
    }

    pNArray = pViewNrmArray;
    pCurTArray = pViewTexMtxArray;

    if (pNArray != NULL) {
        for (u32 i = 0; i < numMtx; i++) {
            math::MTX34& rVMtx = pVArray[i];
            math::MTX33& rNMtx = pNArray[i];
            u32 attr = pModelMtxAttribArray[i];

            if (detail::WorldMtxAttr::IsAllScaleUniform(attr)) {
                if (pCurTArray != NULL) {
                    math::MTX34Copy(&pCurTArray[i], &rVMtx);
                    pCurTArray[i]._03 = pCurTArray[i]._13 = pCurTArray[i]._23 =
                        0.0f;
                }

                math::MTX34ToMTX33(&rNMtx, &rVMtx);
            } else {
                if (pCurTArray != NULL) {
                    math::MTX34InvTranspose(&pCurTArray[i], &rVMtx);
                    math::MTX34ToMTX33(&rNMtx, &pCurTArray[i]);
                } else {
                    math::MTX34InvTranspose(&rNMtx, &rVMtx);
                }
            }
        }
    }

    DC::FlushRangeNoSync(pVArray, sizeVArray);

    if (pNArray != NULL) {
        DC::FlushRangeNoSync(pViewNrmArray, sizeNArray);

        if (pCurTArray != NULL) {
            DC::FlushRangeNoSync(pViewTexMtxArray, sizeTArray);
        }
    }
}

void CalcView_LC(math::MTX34* pViewPosArray, math::MTX33* pViewNrmArray,
                 const math::MTX34* pModelMtxArray,
                 const u32* pModelMtxAttribArray, u32 numMtx,
                 const math::MTX34* pViewMtx, const ResMdl mdl,
                 math::MTX34* pViewTexMtxArray) {

    if (numMtx <= 0) {
        return;
    }

    detail::MtxCacheMap* pMtxCache =
        static_cast<detail::MtxCacheMap*>(ut::LC::GetBase());

    math::MTX34* pCurVArray =
        reinterpret_cast<math::MTX34*>(pMtxCache->currViewArray);
    math::MTX33* pCurNArray =
        reinterpret_cast<math::MTX33*>(pMtxCache->currNrmArray);
    math::MTX34* pCurTArray =
        reinterpret_cast<math::MTX34*>(pMtxCache->currTexArray);

    math::MTX34* pPrevVArray =
        reinterpret_cast<math::MTX34*>(pMtxCache->prevViewArray);
    math::MTX33* pPrevNArray =
        reinterpret_cast<math::MTX33*>(pMtxCache->prevNrmArray);
    math::MTX34* pPrevTArray =
        reinterpret_cast<math::MTX34*>(pMtxCache->prevTexArray);

    u32 sizeVArray = align32(numMtx * sizeof(math::MTX34));
    DC::InvalidateRange(pViewPosArray, sizeVArray);

    u32 queueLen = 1;
    u32 sizeNArray, sizeTArray;

    if (pViewNrmArray != NULL) {
        queueLen++;

        sizeNArray = align32(numMtx * sizeof(math::MTX33));
        DC::InvalidateRange(pViewNrmArray, sizeNArray);

        if (pViewTexMtxArray != NULL) {
            queueLen++;

            sizeTArray = align32(numMtx * sizeof(math::MTX34));
            DC::InvalidateRange(pViewTexMtxArray, sizeTArray);
        }
    }

    math::MTX34* pBbMtxArray = detail::workmem::GetBillboardMtxTemporary();

    ut::LC::QueueWait(0);

    u32 baseMtx;
    for (baseMtx = 0; baseMtx < numMtx; baseMtx += 40) {
        u32 remain = numMtx - baseMtx;

        u32 numBlocks, numBlocksNrm;
        if (remain > 40) {
            remain = 40;
            numBlocks = 60;
            numBlocksNrm = 45;
        } else {
            numBlocks = align32(remain * sizeof(math::MTX34)) / 32;
            numBlocksNrm = align32(remain * sizeof(math::MTX33)) / 32;
        }

        ut::LC::QueueWait(queueLen);

        if (remain > 1) {
            math::MTX34MultArray(pCurVArray, pViewMtx, &pModelMtxArray[baseMtx],
                                 remain);
        } else {
            math::MTX34Mult(pCurVArray, pViewMtx, &pModelMtxArray[baseMtx]);
        }

        for (u32 i = 0; i < remain; i++) {
            u32 attr = pModelMtxAttribArray[baseMtx + i];

            ResNodeData::Billboard bbType =
                detail::WorldMtxAttr::GetBillboard(attr);

            if (bbType != ResNodeData::BILLBOARD_OFF) {
                math::MTX34& rVMtx = pCurVArray[i];

                bbFunc[bbType](&rVMtx, pModelMtxArray,
                               detail::WorldMtxAttr::IsAllScaleUniform(attr),
                               pViewMtx, mdl, baseMtx + i);

                s32 nodeID =
                    mdl.GetResMdlInfo().GetNodeIDFromMtxID(baseMtx + i);

                ResNode node = mdl.GetResNode(static_cast<u32>(nodeID));

                if (node.IsValid() && node.GetChildNode().IsValid()) {
                    math::MTX34 invWorld;

                    u32 ret =
                        math::MTX34Inv(&invWorld, &pModelMtxArray[baseMtx + i]);

                    if (ret == TRUE) {
                        math::MTX34Mult(&pBbMtxArray[baseMtx + i],
                                        &pCurVArray[i], &invWorld);
                    } else {
                        math::MTX34Identity(&pBbMtxArray[baseMtx + i]);
                    }
                }
            } else {
                s32 nodeID =
                    mdl.GetResMdlInfo().GetNodeIDFromMtxID(baseMtx + i);
                if (nodeID < 0) {
                    continue;
                }

                ResNode node = mdl.GetResNode(static_cast<u32>(nodeID));
                if (!node.IsValid()) {
                    continue;
                }

                if (!(node.ref().flags & ResNodeData::FLAG_BILLBOARD_PARENT)) {
                    continue;
                }

                u32 bbMtxID =
                    mdl.GetResNode(node.ref().bbref_nodeid).GetMtxID();

                math::MTX34Mult(&pCurVArray[i], &pBbMtxArray[bbMtxID],
                                &pModelMtxArray[baseMtx + i]);
            }
        }

        ut::LC::StoreBlocks(&pViewPosArray[baseMtx], pCurVArray, numBlocks);

        if (pViewNrmArray != NULL) {
            for (u32 i = 0; i < remain; i++) {
                math::MTX34& rVMtx = pCurVArray[i];
                math::MTX33& rNMtx = pCurNArray[i];
                u32 attr = pModelMtxAttribArray[baseMtx + i];

                if (detail::WorldMtxAttr::IsAllScaleUniform(attr)) {
                    if (pViewTexMtxArray != NULL) {
                        math::MTX34Copy(&pCurTArray[i], &rVMtx);

                        pCurTArray[i]._03 = pCurTArray[i]._13 =
                            pCurTArray[i]._23 = 0.0f;
                    }

                    math::MTX34ToMTX33(&rNMtx, &rVMtx);
                } else {
                    if (pViewTexMtxArray != NULL) {
                        math::MTX34InvTranspose(&pCurTArray[i], &rVMtx);
                        math::MTX34ToMTX33(&rNMtx, &pCurTArray[i]);
                    } else {
                        math::MTX34InvTranspose(&rNMtx, &rVMtx);
                    }
                }
            }
        }

        if (pViewNrmArray != NULL) {
            ut::LC::StoreBlocks(&pViewNrmArray[baseMtx], pCurNArray,
                                numBlocksNrm);

            if (pViewTexMtxArray != NULL) {
                ut::LC::StoreBlocks(&pViewTexMtxArray[baseMtx], pCurTArray,
                                    numBlocks);
            }
        }

        std::swap(pCurVArray, pPrevVArray);
        std::swap(pCurNArray, pPrevNArray);
        std::swap(pCurTArray, pPrevTArray);
    }
}

void CalcView_LC_DMA_ModelMtx(math::MTX34* pViewPosArray,
                              math::MTX33* pViewNrmArray,
                              const math::MTX34* pModelMtxArray,
                              const u32* pModelMtxAttribArray, u32 numMtx,
                              const math::MTX34* pViewMtx, const ResMdl mdl,
                              math::MTX34* pViewTexMtxArray) {

    if (numMtx <= 0) {
        return;
    }

    detail::MtxCacheMap* pMtxCache =
        static_cast<detail::MtxCacheMap*>(ut::LC::GetBase());

    math::MTX34* pCurMArray =
        reinterpret_cast<math::MTX34*>(pMtxCache->currDmaArray);
    math::MTX34* pCurVArray =
        reinterpret_cast<math::MTX34*>(pMtxCache->currViewArray);
    math::MTX33* pCurNArray =
        reinterpret_cast<math::MTX33*>(pMtxCache->currNrmArray);
    math::MTX34* pCurTArray =
        reinterpret_cast<math::MTX34*>(pMtxCache->currTexArray);

    math::MTX34* pPrevMArray =
        reinterpret_cast<math::MTX34*>(pMtxCache->prevDmaArray);
    math::MTX34* pPrevVArray =
        reinterpret_cast<math::MTX34*>(pMtxCache->prevViewArray);
    math::MTX33* pPrevNArray =
        reinterpret_cast<math::MTX33*>(pMtxCache->prevNrmArray);
    math::MTX34* pPrevTArray =
        reinterpret_cast<math::MTX34*>(pMtxCache->prevTexArray);

    u32 sizeVArray = align32(numMtx * sizeof(math::MTX34));
    DC::InvalidateRange(pViewPosArray, sizeVArray);

    u32 queueLen = 1;
    u32 sizeNArray, sizeTArray;

    if (pViewNrmArray != NULL) {
        queueLen++;

        sizeNArray = align32(numMtx * sizeof(math::MTX33));
        DC::InvalidateRange(pViewNrmArray, sizeNArray);

        if (pViewTexMtxArray != NULL) {
            queueLen++;

            sizeTArray = align32(numMtx * sizeof(math::MTX34));
            DC::InvalidateRange(pViewTexMtxArray, sizeTArray);
        }
    }

    math::MTX34* pBbMtxArray = detail::workmem::GetBillboardMtxTemporary();

    ut::LC::QueueWait(0);

    u32 numBlocks;
    if (numMtx > 40) {
        numBlocks = 60;
    } else {
        numBlocks = align32(numMtx * sizeof(math::MTX34)) / 32;
    }

    ut::LC::LoadBlocks(pCurMArray, const_cast<math::MTX34*>(pModelMtxArray),
                       numBlocks);

    if (numMtx > 20) {
        ut::LC::QueueWaitEx(0);
    } else {
        ut::LC::QueueWait(0);
    }

    u32 baseMtx;
    for (baseMtx = 0; baseMtx < numMtx; baseMtx += 40) {
        u32 remain = numMtx - baseMtx;

        u32 numBlocks, numBlocksNrm;
        if (remain > 40) {
            remain = 40;
            numBlocks = 60;
            numBlocksNrm = 45;
        } else {
            numBlocks = align32(remain * sizeof(math::MTX34)) / 32;
            numBlocksNrm = align32(remain * sizeof(math::MTX33)) / 32;
        }

        ut::LC::QueueWait(queueLen);

        if (baseMtx + 40 < numMtx) {
            u32 n = numMtx - baseMtx - 40;

            u32 blocks;
            if (n > 40) {
                blocks = 60;
            } else {
                blocks = align32(n * sizeof(math::MTX34)) / 32;
            }

            ut::LC::LoadBlocks(
                pPrevMArray,
                const_cast<math::MTX34*>(&pModelMtxArray[baseMtx + 40]),
                blocks);
        }

        if (remain > 1) {
            math::MTX34MultArray(pCurVArray, pViewMtx, pCurMArray, remain);
        } else {
            math::MTX34Mult(pCurVArray, pViewMtx, pCurMArray);
        }

        for (u32 i = 0; i < remain; i++) {
            u32 attr = pModelMtxAttribArray[baseMtx + i];

            ResNodeData::Billboard bbType =
                detail::WorldMtxAttr::GetBillboard(attr);

            if (bbType != ResNodeData::BILLBOARD_OFF) {
                math::MTX34& rVMtx = pCurVArray[i];

                bbFunc[bbType](&rVMtx, pModelMtxArray,
                               detail::WorldMtxAttr::IsAllScaleUniform(attr),
                               pViewMtx, mdl, baseMtx + i);

                s32 nodeID =
                    mdl.GetResMdlInfo().GetNodeIDFromMtxID(baseMtx + i);

                ResNode node = mdl.GetResNode(static_cast<u32>(nodeID));

                if (node.IsValid() && node.GetChildNode().IsValid()) {
                    math::MTX34 invWorld;

                    u32 ret =
                        math::MTX34Inv(&invWorld, &pModelMtxArray[baseMtx + i]);

                    if (ret == TRUE) {
                        math::MTX34Mult(&pBbMtxArray[baseMtx + i],
                                        &pCurVArray[i], &invWorld);
                    } else {
                        math::MTX34Identity(&pBbMtxArray[baseMtx + i]);
                    }
                }
            } else {
                s32 nodeID =
                    mdl.GetResMdlInfo().GetNodeIDFromMtxID(baseMtx + i);
                if (nodeID < 0) {
                    continue;
                }

                ResNode node = mdl.GetResNode(static_cast<u32>(nodeID));
                if (!node.IsValid()) {
                    continue;
                }

                if (!(node.ref().flags & ResNodeData::FLAG_BILLBOARD_PARENT)) {
                    continue;
                }

                u32 bbMtxID =
                    mdl.GetResNode(node.ref().bbref_nodeid).GetMtxID();

                math::MTX34Mult(&pCurVArray[i], &pBbMtxArray[bbMtxID],
                                &pModelMtxArray[baseMtx + i]);
            }
        }

        ut::LC::StoreBlocks(&pViewPosArray[baseMtx], pCurVArray, numBlocks);

        if (pViewNrmArray != NULL) {
            for (u32 i = 0; i < remain; i++) {
                math::MTX34& rVMtx = pCurVArray[i];
                math::MTX33& rNMtx = pCurNArray[i];
                u32 attr = pModelMtxAttribArray[baseMtx + i];

                if (detail::WorldMtxAttr::IsAllScaleUniform(attr)) {
                    if (pViewTexMtxArray != NULL) {
                        math::MTX34Copy(&pCurTArray[i], &rVMtx);

                        pCurTArray[i]._03 = pCurTArray[i]._13 =
                            pCurTArray[i]._23 = 0.0f;
                    }

                    math::MTX34ToMTX33(&rNMtx, &rVMtx);
                } else {
                    if (pViewTexMtxArray != NULL) {
                        math::MTX34InvTranspose(&pCurTArray[i], &rVMtx);
                        math::MTX34ToMTX33(&rNMtx, &pCurTArray[i]);
                    } else {
                        math::MTX34InvTranspose(&rNMtx, &rVMtx);
                    }
                }
            }
        }

        if (pViewNrmArray != NULL) {
            ut::LC::StoreBlocks(&pViewNrmArray[baseMtx], pCurNArray,
                                numBlocksNrm);

            if (pViewTexMtxArray != NULL) {
                ut::LC::StoreBlocks(&pViewTexMtxArray[baseMtx], pCurTArray,
                                    numBlocks);
            }
        }

        std::swap(pCurMArray, pPrevMArray);
        std::swap(pCurVArray, pPrevVArray);
        std::swap(pCurNArray, pPrevNArray);
        std::swap(pCurTArray, pPrevTArray);
    }
}

} // namespace g3d
} // namespace nw4r
