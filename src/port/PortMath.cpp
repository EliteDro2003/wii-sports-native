#include <types.h>

#include <revolution/MTX.h>

#include <cmath>
#include <cstring>

// Matrix functions of the Wii SDK that use the paired singles of its processor.
// This is the same math in plain C++. All of them allow the output to be one of
// the inputs, like the originals.
//
// The Wii rounds a product and a sum together. Here both are rounded, so the last
// bits of a result can differ.

namespace {

// Gets the inverse of the 3x3 part. Returns false if there is none.
bool Invert3x3(const Mtx m, f32 out[3][3]) {
    const f32 det = m[0][0] * m[1][1] * m[2][2] + m[0][1] * m[1][2] * m[2][0] +
                    m[0][2] * m[1][0] * m[2][1] - m[2][0] * m[1][1] * m[0][2] -
                    m[1][0] * m[0][1] * m[2][2] - m[0][0] * m[2][1] * m[1][2];
    if (det == 0.0f) {
        return false;
    }

    const f32 s = 1.0f / det;
    out[0][0] = (m[1][1] * m[2][2] - m[2][1] * m[1][2]) * s;
    out[0][1] = -(m[0][1] * m[2][2] - m[2][1] * m[0][2]) * s;
    out[0][2] = (m[0][1] * m[1][2] - m[1][1] * m[0][2]) * s;
    out[1][0] = -(m[1][0] * m[2][2] - m[2][0] * m[1][2]) * s;
    out[1][1] = (m[0][0] * m[2][2] - m[2][0] * m[0][2]) * s;
    out[1][2] = -(m[0][0] * m[1][2] - m[1][0] * m[0][2]) * s;
    out[2][0] = (m[1][0] * m[2][1] - m[2][0] * m[1][1]) * s;
    out[2][1] = -(m[0][0] * m[2][1] - m[2][0] * m[0][1]) * s;
    out[2][2] = (m[0][0] * m[1][1] - m[1][0] * m[0][1]) * s;
    return true;
}

// Writes one row of a matrix
void SetRow(f32* pRow, f32 x, f32 y, f32 z, f32 w) {
    pRow[0] = x;
    pRow[1] = y;
    pRow[2] = z;
    pRow[3] = w;
}

} // namespace

extern "C" {

void PSMTXIdentity(Mtx m) {
    PSMTXScale(m, 1.0f, 1.0f, 1.0f);
}

void PSMTXCopy(const Mtx src, Mtx dst) {
    std::memmove(dst, src, sizeof(Mtx));
}

// The result can be one of the two matrices, so it is made in a copy. The same
// goes for PSMTXTranspose
void PSMTXConcat(const Mtx a, const Mtx b, Mtx ab) {
    Mtx out;

    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++) {
            out[i][j] =
                a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
        }
        out[i][3] += a[i][3];
    }

    std::memcpy(ab, out, sizeof(Mtx));
}

// The second and third argument are arrays of count matrices
void PSMTXConcatArray(const Mtx a, const Mtx b, Mtx ab, u32 count) {
    // The first matrix can be a part of the output
    Mtx first;
    std::memcpy(first, a, sizeof(Mtx));

    for (u32 i = 0; i < count; i++) {
        PSMTXConcat(first, b + i * 3, ab + i * 3);
    }
}

void PSMTXTranspose(const Mtx src, Mtx dst) {
    Mtx out;

    for (int i = 0; i < 3; i++) {
        SetRow(out[i], src[0][i], src[1][i], src[2][i], 0.0f);
    }

    std::memcpy(dst, out, sizeof(Mtx));
}

// Returns 0 if the matrix has no inverse. dst is not changed then
u32 PSMTXInverse(const Mtx src, Mtx dst) {
    f32 inv[3][3];
    if (!Invert3x3(src, inv)) {
        return 0;
    }

    const f32 x = src[0][3];
    const f32 y = src[1][3];
    const f32 z = src[2][3];

    for (int i = 0; i < 3; i++) {
        SetRow(dst[i], inv[i][0], inv[i][1], inv[i][2],
               -inv[i][0] * x - inv[i][1] * y - inv[i][2] * z);
    }
    return 1;
}

// The inverse, turned over. Normals need it. Without the translation
u32 PSMTXInvXpose(const Mtx src, Mtx dst) {
    f32 inv[3][3];
    if (!Invert3x3(src, inv)) {
        return 0;
    }

    for (int i = 0; i < 3; i++) {
        SetRow(dst[i], inv[0][i], inv[1][i], inv[2][i], 0.0f);
    }
    return 1;
}

void PSMTXRotRad(Mtx m, char axis, f32 rad) {
    const f32 s = std::sin(rad);
    const f32 c = std::cos(rad);

    switch (axis) {
    case 'x':
    case 'X': {
        SetRow(m[0], 1.0f, 0.0f, 0.0f, 0.0f);
        SetRow(m[1], 0.0f, c, -s, 0.0f);
        SetRow(m[2], 0.0f, s, c, 0.0f);
        break;
    }

    case 'y':
    case 'Y': {
        SetRow(m[0], c, 0.0f, s, 0.0f);
        SetRow(m[1], 0.0f, 1.0f, 0.0f, 0.0f);
        SetRow(m[2], -s, 0.0f, c, 0.0f);
        break;
    }

    case 'z':
    case 'Z': {
        SetRow(m[0], c, -s, 0.0f, 0.0f);
        SetRow(m[1], s, c, 0.0f, 0.0f);
        SetRow(m[2], 0.0f, 0.0f, 1.0f, 0.0f);
        break;
    }
    }
}

// Around any axis. The axis can have any length
void PSMTXRotAxisRad(Mtx m, const Vec* axis, f32 rad) {
    const f32 s = std::sin(rad);
    const f32 c = std::cos(rad);
    const f32 t = 1.0f - c;

    const f32 scale = 1.0f / std::sqrt(axis->x * axis->x + axis->y * axis->y +
                                       axis->z * axis->z);
    const f32 x = axis->x * scale;
    const f32 y = axis->y * scale;
    const f32 z = axis->z * scale;

    SetRow(m[0], t * x * x + c, t * x * y - s * z, t * x * z + s * y, 0.0f);
    SetRow(m[1], t * x * y + s * z, t * y * y + c, t * y * z - s * x, 0.0f);
    SetRow(m[2], t * x * z - s * y, t * y * z + s * x, t * z * z + c, 0.0f);
}

void PSMTXTrans(Mtx m, f32 x, f32 y, f32 z) {
    SetRow(m[0], 1.0f, 0.0f, 0.0f, x);
    SetRow(m[1], 0.0f, 1.0f, 0.0f, y);
    SetRow(m[2], 0.0f, 0.0f, 1.0f, z);
}

// The same as a translation after src. PSMTXScaleApply does it with a scale
void PSMTXTransApply(const Mtx src, Mtx dst, f32 x, f32 y, f32 z) {
    PSMTXCopy(src, dst);
    dst[0][3] += x;
    dst[1][3] += y;
    dst[2][3] += z;
}

void PSMTXScale(Mtx m, f32 x, f32 y, f32 z) {
    SetRow(m[0], x, 0.0f, 0.0f, 0.0f);
    SetRow(m[1], 0.0f, y, 0.0f, 0.0f);
    SetRow(m[2], 0.0f, 0.0f, z, 0.0f);
}

void PSMTXScaleApply(const Mtx src, Mtx dst, f32 x, f32 y, f32 z) {
    for (int i = 0; i < 4; i++) {
        dst[0][i] = src[0][i] * x;
        dst[1][i] = src[1][i] * y;
        dst[2][i] = src[2][i] * z;
    }
}

void PSMTXQuat(Mtx m, const Quaternion* quat) {
    const f32 x = quat->x;
    const f32 y = quat->y;
    const f32 z = quat->z;
    const f32 w = quat->w;
    const f32 s = 2.0f / (x * x + y * y + z * z + w * w);

    SetRow(m[0], 1.0f - s * (y * y + z * z), s * (x * y - w * z),
           s * (x * z + w * y), 0.0f);
    SetRow(m[1], s * (x * y + w * z), 1.0f - s * (x * x + z * z),
           s * (y * z - w * x), 0.0f);
    SetRow(m[2], s * (x * z - w * y), s * (y * z + w * x),
           1.0f - s * (x * x + y * y), 0.0f);
}

void PSMTXMultVec(const Mtx mtx, const Vec* vec, Vec* out) {
    const Vec v = *vec;

    out->x = mtx[0][0] * v.x + mtx[0][1] * v.y + mtx[0][2] * v.z + mtx[0][3];
    out->y = mtx[1][0] * v.x + mtx[1][1] * v.y + mtx[1][2] * v.z + mtx[1][3];
    out->z = mtx[2][0] * v.x + mtx[2][1] * v.y + mtx[2][2] * v.z + mtx[2][3];
}

void PSVECScale(const Vec* in, Vec* out, f32 scale) {
    out->x = in->x * scale;
    out->y = in->y * scale;
    out->z = in->z * scale;
}

void PSVECCrossProduct(const Vec* a, const Vec* b, Vec* prod) {
    const Vec u = *a;
    const Vec v = *b;

    prod->x = u.y * v.z - u.z * v.y;
    prod->y = u.z * v.x - u.x * v.z;
    prod->z = u.x * v.y - u.y * v.x;
}

void PSQUATMultiply(const Quaternion* a, const Quaternion* b,
                    Quaternion* prod) {
    const Quaternion p = *a;
    const Quaternion q = *b;

    prod->x = p.w * q.x + p.x * q.w + p.y * q.z - p.z * q.y;
    prod->y = p.w * q.y + p.y * q.w + p.z * q.x - p.x * q.z;
    prod->z = p.w * q.z + p.z * q.w + p.x * q.y - p.y * q.x;
    prod->w = p.w * q.w - p.x * q.x - p.y * q.y - p.z * q.z;
}

// Gives 0 for a quaternion that is too short
void PSQUATNormalize(const Quaternion* in, Quaternion* out) {
    const f32 sq =
        in->x * in->x + in->y * in->y + in->z * in->z + in->w * in->w;
    const f32 scale = sq >= 0.00001f ? 1.0f / std::sqrt(sq) : 0.0f;

    out->x = in->x * scale;
    out->y = in->y * scale;
    out->z = in->z * scale;
    out->w = in->w * scale;
}

} // extern "C"
