#include <nw4r/math.h>

namespace nw4r {
namespace math {

VEC3* VEC3Maximize(VEC3* pOut, const VEC3* pA, const VEC3* pB) {
    pOut->x = FSelect(pA->x - pB->x, pA->x, pB->x);
    pOut->y = FSelect(pA->y - pB->y, pA->y, pB->y);
    pOut->z = FSelect(pA->z - pB->z, pA->z, pB->z);

    return pOut;
}

VEC3* VEC3Minimize(VEC3* pOut, const VEC3* pA, const VEC3* pB) {
    pOut->x = FSelect(pB->x - pA->x, pA->x, pB->x);
    pOut->y = FSelect(pB->y - pA->y, pA->y, pB->y);
    pOut->z = FSelect(pB->z - pA->z, pA->z, pB->z);

    return pOut;
}

MTX33* MTX33Identity(MTX33* pMtx) {
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            pMtx->m[i][j] = i == j ? 1.0f : 0.0f;
        }
    }

    return pMtx;
}

MTX33* MTX34ToMTX33(MTX33* pOut, const MTX34* pIn) {
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            pOut->m[i][j] = pIn->m[i][j];
        }
    }

    return pOut;
}

/**
 * @brief Inverts the 3x3 part of a matrix and transposes the result
 *
 * @return FALSE if there is no inverse. pOut does not change then
 */
u32 MTX34InvTranspose(MTX33* pOut, const MTX34* pIn) {
    f32 a = pIn->_00, b = pIn->_01, c = pIn->_02;
    f32 d = pIn->_10, e = pIn->_11, f = pIn->_12;
    f32 g = pIn->_20, h = pIn->_21, i = pIn->_22;

    // Cofactors
    f32 c00 = e * i - h * f, c01 = f * g - i * d, c02 = d * h - e * g;
    f32 c10 = h * c - b * i, c11 = i * a - c * g, c12 = b * g - a * h;
    f32 c20 = b * f - e * c, c21 = c * d - f * a, c22 = a * e - b * d;

    f32 det = a * c00 + d * c10 + g * c20;
    if (det == 0.0f) {
        return FALSE;
    }

    f32 inv = FInv(det);
    *pOut = MTX33(c00 * inv, c01 * inv, c02 * inv, //
                  c10 * inv, c11 * inv, c12 * inv, //
                  c20 * inv, c21 * inv, c22 * inv);
    return TRUE;
}

MTX34* MTX34Zero(MTX34* pMtx) {
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++) {
            pMtx->m[i][j] = 0.0f;
        }
    }

    return pMtx;
}

MTX34* MTX34Scale(MTX34* pOut, const MTX34* pIn, const VEC3* pScale) {
    // pScale can point into pOut
    const VEC3 scale = *pScale;

    for (int i = 0; i < 3; i++) {
        pOut->m[i][0] = pIn->m[i][0] * scale.x;
        pOut->m[i][1] = pIn->m[i][1] * scale.y;
        pOut->m[i][2] = pIn->m[i][2] * scale.z;
        pOut->m[i][3] = pIn->m[i][3];
    }

    return pOut;
}

MTX34* MTX34Trans(MTX34* pOut, const MTX34* pIn, const VEC3* pTrans) {
    // pTrans can point into pOut
    const VEC3 trans = *pTrans;

    for (int i = 0; i < 3; i++) {
        f32 x = pIn->m[i][0], y = pIn->m[i][1], z = pIn->m[i][2];
        pOut->m[i][3] =
            x * trans.x + y * trans.y + z * trans.z + pIn->m[i][3];
        pOut->m[i][0] = x;
        pOut->m[i][1] = y;
        pOut->m[i][2] = z;
    }

    return pOut;
}

MTX34* MTX34RotAxisFIdx(MTX34* pMtx, const VEC3* pAxis, f32 fidx) {
    PSMTXRotAxisRad(*pMtx, *pAxis, NW4R_MATH_FIDX_TO_RAD(fidx));
    return pMtx;
}

MTX34* MTX34RotXYZFIdx(MTX34* pMtx, f32 fx, f32 fy, f32 fz) {
    f32 sx, cx;
    SinCosFIdx(&sx, &cx, fx);
    f32 sy, cy;
    SinCosFIdx(&sy, &cy, fy);
    f32 sz, cz;
    SinCosFIdx(&sz, &cz, fz);

    pMtx->_20 = -sy;
    pMtx->_00 = cz * cy;
    pMtx->_10 = sz * cy;
    pMtx->_21 = cy * sx;
    pMtx->_22 = cy * cx;

    f32 cx_sz = cx * sz;
    f32 sx_cz = sx * cz;
    pMtx->_01 = sx_cz * sy - cx_sz;
    pMtx->_12 = cx_sz * sy - sx_cz;

    f32 sx_sz = sx * sz;
    f32 cx_cz = cx * cz;
    pMtx->_02 = cx_cz * sy + sx_sz;
    pMtx->_11 = sx_sz * sy + cx_cz;

    pMtx->_03 = 0.0f;
    pMtx->_13 = 0.0f;
    pMtx->_23 = 0.0f;

    return pMtx;
}

VEC3* VEC3TransformNormal(VEC3* pOut, const MTX34* pMtx, const VEC3* pVec) {
    VEC3 tmp;
    tmp.x = pMtx->_00 * pVec->x + pMtx->_01 * pVec->y + pMtx->_02 * pVec->z;
    tmp.y = pMtx->_10 * pVec->x + pMtx->_11 * pVec->y + pMtx->_12 * pVec->z;
    tmp.z = pMtx->_20 * pVec->x + pMtx->_21 * pVec->y + pMtx->_22 * pVec->z;

    pOut->x = tmp.x;
    pOut->y = tmp.y;
    pOut->z = tmp.z;

    return pOut;
}

MTX44* MTX44Identity(MTX44* pMtx) {
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            pMtx->m[i][j] = i == j ? 1.0f : 0.0f;
        }
    }

    return pMtx;
}

MTX44* MTX44Copy(MTX44* pDst, const MTX44* pSrc) {
    *pDst = *pSrc;
    return pDst;
}

} // namespace math
} // namespace nw4r
