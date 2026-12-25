#include <nw4r/g3d.h>
#include <nw4r/math.h>

namespace nw4r {
namespace g3d {

void CalcVtx(ResMdl mdl, AnmObjShp* pAnmShp, ResVtxPosData** ppVtxPosTable,
             ResVtxNrmData** ppVtxNrmTable, ResVtxClrData** ppVtxClrTable) {

    u32 numVtxPos = mdl.GetResVtxPosNumEntries();

    for (u32 id = 0; id < numVtxPos; id++) {
        if (!pAnmShp->TestExistence(id)) {
            continue;
        }

        ShpAnmResult result;
        const ShpAnmResult* pResult = pAnmShp->GetResult(&result, id);

        if (!(pResult->flags & ShpAnmResult::FLAG_ANM_EXISTS)) {
            continue;
        }

        if (pResult->flags & ShpAnmResult::FLAG_ANM_VTXPOS) {
            struct KeyShape {
                const math::VEC3* pVtx; // at 0x0
                f32 weight;             // at 0x4
            };

            ResVtxPos basePos = pResult->baseShapeVtxSet.resVtxPos;

            KeyShape keyShape[ShpAnmResult::MAX_KEY_SHAPE + 1];
            int numKeyShape = 0;

            ResVtxPos vtxPos(ppVtxPosTable[id]);
            math::VEC3* pVtxPosBuf = static_cast<math::VEC3*>(vtxPos.GetData());

            if (pResult->baseShapeWeight != 0.0f) {
                const math::VEC3* pBase;
                u8 stride;

                basePos.GetArray(reinterpret_cast<const void**>(&pBase),
                                 &stride);

                keyShape[numKeyShape].pVtx = pBase;
                keyShape[numKeyShape].weight = pResult->baseShapeWeight;
                numKeyShape++;
            }

            for (int i = 0; i < static_cast<int>(pResult->numKeyShape); i++) {
                if (pResult->keyShape[i].weight == 0.0f) {
                    continue;
                }

                ResVtxPos key(pResult->keyShape[i].vtxSet.resVtxPos);
                const void* pData = key.GetData();

                keyShape[numKeyShape].pVtx =
                    static_cast<const math::VEC3*>(pData);
                keyShape[numKeyShape].weight = pResult->keyShape[i].weight;
                numKeyShape++;
            }

            u32 numVtx = basePos.GetNumVtxPos();

            // clang-format off
            const math::VEC3* const pVtxPosBufEnd = reinterpret_cast<const math::VEC3*>(
                reinterpret_cast<const u8*>(pVtxPosBuf) + numVtx * sizeof(math::VEC3));
            // clang-format on

            const KeyShape* const pKeyEnd = keyShape + numKeyShape;

            for (; pVtxPosBuf < pVtxPosBufEnd; pVtxPosBuf++) {
                math::VEC3 sum(0.0f, 0.0f, 0.0f);

                for (KeyShape* pKey = keyShape; pKey < pKeyEnd; pKey++) {
                    sum.x += pKey->pVtx->x * pKey->weight;
                    sum.y += pKey->pVtx->y * pKey->weight;
                    sum.z += pKey->pVtx->z * pKey->weight;
                    pKey->pVtx++;
                }

                *pVtxPosBuf = sum;
            }

            DC::StoreRange(vtxPos.GetData(), numVtx * sizeof(math::VEC3));
        }

        if ((pResult->flags & ShpAnmResult::FLAG_ANM_VTXNRM) &&
            ppVtxNrmTable != NULL) {

            struct KeyShape {
                const math::VEC3* pVtx; // at 0x0
                f32 weight;             // at 0x4
            };

            ResVtxNrm baseNrm = pResult->baseShapeVtxSet.resVtxNrm;

            KeyShape keyShape[ShpAnmResult::MAX_KEY_SHAPE + 1];
            int numKeyShape = 0;

            ResVtxNrm vtxNrm(ppVtxNrmTable[baseNrm.GetID()]);
            math::VEC3* pVtxNrmBuf = static_cast<math::VEC3*>(vtxNrm.GetData());

            if (pResult->baseShapeWeight != 0.0f) {
                const math::VEC3* pBase;
                u8 stride;

                baseNrm.GetArray(reinterpret_cast<const void**>(&pBase),
                                 &stride);

                keyShape[numKeyShape].pVtx = pBase;
                keyShape[numKeyShape].weight = pResult->baseShapeWeight;
                numKeyShape++;
            }

            for (int i = 0; i < static_cast<int>(pResult->numKeyShape); i++) {
                if (pResult->keyShape[i].weight == 0.0f) {
                    continue;
                }

                ResVtxNrm key(pResult->keyShape[i].vtxSet.resVtxNrm);
                const void* pData = key.GetData();

                keyShape[numKeyShape].pVtx =
                    static_cast<const math::VEC3*>(pData);
                keyShape[numKeyShape].weight = pResult->keyShape[i].weight;
                numKeyShape++;
            }

            u32 numVtx = baseNrm.GetNumVtxNrm();

            // clang-format off
            const math::VEC3* const pVtxNrmBufEnd = reinterpret_cast<const math::VEC3*>(
                reinterpret_cast<const u8*>(pVtxNrmBuf) + numVtx * sizeof(math::VEC3));
            // clang-format on

            const KeyShape* const pKeyEnd = keyShape + numKeyShape;

            for (; pVtxNrmBuf < pVtxNrmBufEnd; pVtxNrmBuf++) {
                math::VEC3 sum(0.0f, 0.0f, 0.0f);

                for (KeyShape* pKey = keyShape; pKey < pKeyEnd; pKey++) {
                    sum.x += pKey->pVtx->x * pKey->weight;
                    sum.y += pKey->pVtx->y * pKey->weight;
                    sum.z += pKey->pVtx->z * pKey->weight;
                    pKey->pVtx++;
                }

                *pVtxNrmBuf = sum;
            }

            DC::StoreRange(vtxNrm.GetData(), numVtx * sizeof(math::VEC3));
        }

        if ((pResult->flags & ShpAnmResult::FLAG_ANM_VTXCLR) &&
            ppVtxClrTable != NULL) {

            struct KeyShape {
                const ut::Color* pVtx; // at 0x0
                f32 weight;            // at 0x4
            };

            ResVtxClr baseClr = pResult->baseShapeVtxSet.resVtxClr;

            KeyShape keyShape[ShpAnmResult::MAX_KEY_SHAPE + 1];
            int numKeyShape = 0;

            ResVtxClr vtxClr(ppVtxClrTable[baseClr.GetID()]);
            ut::Color* pVtxClrBuf = static_cast<ut::Color*>(vtxClr.GetData());

            if (pResult->baseShapeWeight != 0.0f) {
                const ut::Color* pBase;
                u8 stride;

                baseClr.GetArray(reinterpret_cast<const void**>(&pBase),
                                 &stride);

                keyShape[numKeyShape].pVtx = pBase;
                keyShape[numKeyShape].weight = pResult->baseShapeWeight;
                numKeyShape++;
            }

            for (int i = 0; i < static_cast<int>(pResult->numKeyShape); i++) {
                if (pResult->keyShape[i].weight == 0.0f) {
                    continue;
                }

                ResVtxClr key(pResult->keyShape[i].vtxSet.resVtxClr);
                const void* pData = key.GetData();

                keyShape[numKeyShape].pVtx =
                    static_cast<const ut::Color*>(pData);
                keyShape[numKeyShape].weight = pResult->keyShape[i].weight;
                numKeyShape++;
            }

            u32 numVtx = baseClr.GetNumVtxClr();

            // clang-format off
            const ut::Color* const pVtxClrBufEnd = reinterpret_cast<const ut::Color*>(
                reinterpret_cast<const u8*>(pVtxClrBuf) + numVtx * sizeof(ut::Color));
            // clang-format on

            const KeyShape* const pKeyEnd = keyShape + numKeyShape;

            for (; pVtxClrBuf < pVtxClrBufEnd; pVtxClrBuf++) {
                f32 r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;

                for (KeyShape* pKey = keyShape; pKey < pKeyEnd; pKey++) {
                    r += pKey->pVtx->r * pKey->weight;
                    g += pKey->pVtx->g * pKey->weight;
                    b += pKey->pVtx->b * pKey->weight;
                    a += pKey->pVtx->a * pKey->weight;
                    pKey->pVtx++;
                }

                pVtxClrBuf->r = __OSf32tou8(r);
                pVtxClrBuf->g = __OSf32tou8(g);
                pVtxClrBuf->b = __OSf32tou8(b);
                pVtxClrBuf->a = __OSf32tou8(a);
            }

            DC::StoreRange(vtxClr.GetData(), numVtx * sizeof(ut::Color));
        }
    }
}

} // namespace g3d
} // namespace nw4r
