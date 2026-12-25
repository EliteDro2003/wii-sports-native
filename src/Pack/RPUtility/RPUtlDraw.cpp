#include <Pack/RPGraphics/RPGrpCamera.h>
#include <Pack/RPGraphics/RPGrpModel.h>
#include <Pack/RPGraphics/RPGrpModelMaterial.h>
#include <Pack/RPGraphics/RPGrpRenderer.h>
#include <Pack/RPGraphics/RPGrpScreen.h>
#include <Pack/RPKernel/RPSysTextWriter.h>
#include <Pack/RPUtility/RPUtlLytBase.h>

#include <egg/gfxe/eggDrawGX.h>
#include <egg/gfxe/eggFrustum.h>
#include <egg/gfxe/eggScreen.h>

#include <nw4r/math.h>

#include <revolution/GX.h>

// NOTE: No official symbols exist for this translation unit. Names are guesses.
// Drawing helpers of Bowling, mostly for its debug displays. Colors are
// 0xAARRGGBB. Line widths are in 1/6 pixels (see GXSetLineWidth).

// Converts a 0xAARRGGBB color.
#define ARGB_TO_COLOR(argb)                                                    \
    nw4r::ut::Color((argb) >> 16, (argb) >> 8, (argb), (argb) >> 24)

inline void SetArgb(GXColor& rColor, u32 argb) {
    rColor.a = argb >> 24;
    rColor.r = argb >> 16;
    rColor.g = argb >> 8;
    rColor.b = argb;
}

// The same body as RPUtlDrawLine, which the original inlines in RPUtlDrawRect.
inline void DrawLine2D(u32 argb, u8 width, f32 x1, f32 y1, f32 x2, f32 y2) {
    GXColor color;
    color.a = (argb >> 24) & 0xFF;
    color.r = (argb >> 16) & 0xFF;
    color.g = (argb >> 8) & 0xFF;
    color.b = argb & 0xFF;

    // The positions need no transformation
    nw4r::math::MTX34 ident;
    ident._00 = 1.0f;
    ident._01 = 0.0f;
    ident._02 = 0.0f;
    ident._03 = 0.0f;
    ident._10 = 0.0f;
    ident._11 = 1.0f;
    ident._12 = 0.0f;
    ident._13 = 0.0f;
    ident._20 = 0.0f;
    ident._21 = 0.0f;
    ident._22 = 1.0f;
    ident._23 = 0.0f;

    GXLoadPosMtxImm(ident, GX_PNMTX0);
    EGG::DrawGX::BeginDrawLine(EGG::DrawGX::COLORCHAN_COLOR,
                               EGG::DrawGX::ZMODE_ALWAYS);

    nw4r::math::VEC3 points[2];
    points[0].x = x1;
    points[0].y = y1;
    points[0].z = 0.0f;
    points[1].x = x2;
    points[1].y = y2;
    points[1].z = 0.0f;
    EGG::DrawGX::DrawLine(points, 2, color, width);
}

// An unused global whose constructors do nothing. It leaves an empty static
// initializer.
static nw4r::math::VEC3 sUnused[2] = {nw4r::math::VEC3(), nw4r::math::VEC3()};

/**
 * @brief Draws the outline of a rectangle
 */
extern "C" void RPUtlDrawRect(u32 argb, u8 width, f32 left, f32 top, f32 right,
                              f32 bottom) {
    DrawLine2D(argb, width, left, top, right, top);
    DrawLine2D(argb, width, left, top, left, bottom);
    DrawLine2D(argb, width, left, bottom, right, bottom);
    DrawLine2D(argb, width, right, top, right, bottom);
}

/**
 * @brief Draws a filled rectangle between two corners
 */
extern "C" void RPUtlDrawFillRect(u32 argb, f32 x1, f32 y1, f32 x2, f32 y2) {
    RPGrpRenderer::GetCurrentScreen()->BeginDrawQuad();
    GXColor color;
    SetArgb(color, argb);
    RPGrpRenderer::GetCurrentScreen()->DrawQuad(x1, y1, x2, y2, color);
}

/**
 * @brief Draws a line in front of everything drawn so far
 */
extern "C" void RPUtlDrawLine(u32 argb, u8 width, f32 x1, f32 y1, f32 x2,
                              f32 y2) {
    GXColor color;
    SetArgb(color, argb);

    // The positions need no transformation
    nw4r::math::MTX34 ident;
    ident._00 = 1.0f;
    ident._01 = 0.0f;
    ident._02 = 0.0f;
    ident._03 = 0.0f;
    ident._10 = 0.0f;
    ident._11 = 1.0f;
    ident._12 = 0.0f;
    ident._13 = 0.0f;
    ident._20 = 0.0f;
    ident._21 = 0.0f;
    ident._22 = 1.0f;
    ident._23 = 0.0f;

    GXLoadPosMtxImm(ident, GX_PNMTX0);
    EGG::DrawGX::BeginDrawLine(EGG::DrawGX::COLORCHAN_COLOR,
                               EGG::DrawGX::ZMODE_ALWAYS);

    nw4r::math::VEC3 points[2];
    points[0].x = x1;
    points[0].y = y1;
    points[0].z = 0.0f;
    points[1].x = x2;
    points[1].y = y2;
    points[1].z = 0.0f;
    EGG::DrawGX::DrawLine(points, 2, color, width);
}

/**
 * @brief Starts a triangle strip in one color
 * @details The caller sends the vertices with RPUtlDrawVertex3D and then calls
 * RPUtlDrawEndStrip.
 *
 * @param argb Color
 * @param verts Number of vertices that follow
 * @param zmode Depth test
 */
extern "C" void RPUtlDrawBeginStrip(u32 argb, int verts,
                                    EGG::DrawGX::ZMode zmode) {
    GXColor color;
    SetArgb(color, argb);
    nw4r::math::MTX34 ident;

    ident._00 = 1.0f;
    ident._01 = 0.0f;
    ident._02 = 0.0f;
    ident._03 = 0.0f;
    ident._10 = 0.0f;
    ident._11 = 1.0f;
    ident._12 = 0.0f;
    ident._13 = 0.0f;
    ident._20 = 0.0f;
    ident._21 = 0.0f;
    ident._22 = 1.0f;
    ident._23 = 0.0f;

    GXLoadPosMtxImm(ident, GX_PNMTX0);
    EGG::DrawGX::BeginDrawLine(EGG::DrawGX::COLORCHAN_COLOR, zmode);
    GXSetChanMatColor(GX_COLOR0A0, color);
    GXBegin(GX_TRIANGLESTRIP, GX_VTXFMT0, verts);
}

/**
 * @brief Sends a vertex of a strip
 */
extern "C" void RPUtlDrawVertex3D(f32 x, f32 y, f32 z) {
    GXPosition3f32(x, y, z);
}

/**
 * @brief Ends a strip
 */
extern "C" void RPUtlDrawEndStrip() {
    GXEnd();
}

/**
 * @brief Starts a line through several points
 * @details The caller sends the points with RPUtlDrawVertex2D and then calls
 * RPUtlDrawEndLine.
 *
 * @param argb Color
 * @param verts Number of points that follow
 * @param width Line width in 1/6 pixels
 */
void RPUtlLytBase::beginDrawLine(u32 argb, int verts, u8 width) {
    GXColor color;
    SetArgb(color, argb);
    nw4r::math::MTX34 ident;

    ident._00 = 1.0f;
    ident._01 = 0.0f;
    ident._02 = 0.0f;
    ident._03 = 0.0f;
    ident._10 = 0.0f;
    ident._11 = 1.0f;
    ident._12 = 0.0f;
    ident._13 = 0.0f;
    ident._20 = 0.0f;
    ident._21 = 0.0f;
    ident._22 = 1.0f;
    ident._23 = 0.0f;

    GXLoadPosMtxImm(ident, GX_PNMTX0);
    EGG::DrawGX::BeginDrawLine(EGG::DrawGX::COLORCHAN_COLOR,
                               EGG::DrawGX::ZMODE_ALWAYS);
    GXSetChanMatColor(GX_COLOR0A0, color);
    GXSetLineWidth(width, 0);
    GXBegin(GX_LINESTRIP, GX_VTXFMT0, verts);
}

/**
 * @brief Ends a line
 */
extern "C" void RPUtlDrawEndLine() {
    GXEnd();
}

/**
 * @brief Sends a point of a line
 */
extern "C" void RPUtlDrawVertex2D(f32 x, f32 y) {
    GXPosition3f32(x, y, 0.0f);
}

/**
 * @brief Prints a debug text, centered vertically on a position
 * @note The position comes first: RPBowScene::OnUserDraw loads x before the
 * text, and arguments are evaluated from the last to the first. The order of
 * the other parameters is a guess.
 *
 * @param x X position
 * @param y Y position
 * @param pMsg Text
 * @param argb Color
 * @param centerH Whether to center the text horizontally too. Otherwise it
 * starts at x.
 * @param scale Scale (1 gives a font scale of 0.7)
 */
extern "C" void RPUtlDrawText(f32 x, f32 y, const char* pMsg, u32 argb,
                              BOOL centerH, f32 scale) {
    RPSysTextWriter* pWriter = RPSysTextWriter::GetInstance();
    if (pWriter == NULL) {
        return;
    }

    pWriter->Begin();

    u32 oldFlag = pWriter->GetDrawFlag();
    // 0x100 centers the text vertically, 0x10 horizontally
    if (!centerH) {
        pWriter->SetDrawFlag(0x100);
    } else {
        pWriter->SetDrawFlag(0x110);
    }

    pWriter->SetTextColor(ARGB_TO_COLOR(argb));
    f32 size = 0.7f * scale;
    pWriter->SetScale(size, size);
    pWriter->Printf(x, y, pMsg);

    pWriter->SetDrawFlag(oldFlag);
    pWriter->End();
}

/**
 * @brief Gets a constant color of a material
 *
 * @param pModel Model
 * @param entry Material index
 * @param idx Color index
 */
extern "C" GXColor RPUtlDrawGetMatColor(RPGrpModel* pModel, int entry,
                                        int idx) {
    return pModel->GetMaterial(static_cast<u16>(entry))
        ->GetMatTevColor()
        ->kColors[static_cast<u8>(idx)];
}

/**
 * @brief Sets a constant color of one material or of all materials
 *
 * @param pModel Model
 * @param entry Material index (0xFFFF for all)
 * @param idx Color index
 * @param pColor New color
 */
extern "C" void RPUtlDrawSetMatColor(RPGrpModel* pModel, int entry, int idx,
                                     const GXColor* pColor) {
    const u16 material = static_cast<u16>(entry);

    for (int i = 0; i < pModel->GetMaterialNum(); i++) {
        if (i == material || material == 0xFFFF) {
            RPGrpModelMaterial* pMaterial = pModel->GetMaterial(i);
            pMaterial->GetMatTevColor()->SetTevKColor(static_cast<u8>(idx),
                                                      *pColor);
            pMaterial->SetSyncFlags(RPGrpModelMaterial::ESyncFlag_ResMatTev);
        }
    }
}

/**
 * @brief The four side planes of a view frustum: left, top, right, bottom
 * @details RPBowObjManager owns it. The local vectors are in camera space, the
 * others in world space.
 */
struct RPUtlLytClipper {
    // From the camera to the middle of each side of the screen
    nw4r::math::VEC3 mLocalEdges[4];   // at 0x0
    nw4r::math::VEC3 mEdges[4];        // at 0x30
    // Normals of the planes. They point into the frustum.
    nw4r::math::VEC3 mLocalNormals[4]; // at 0x60
    nw4r::math::VEC3 mNormals[4];      // at 0x90
    nw4r::math::VEC3 mOrigin;          // at 0xC0, position of the camera
};

/**
 * @brief Sets the planes from a projection and a camera
 */
extern "C" void RPUtlDrawSetupClipper(RPUtlLytClipper* pClipper,
                                      const EGG::Frustum* pFrustum,
                                      const RPGrpCamera* pCamera) {
    f32 near = pFrustum->GetNearZ();
    f32 aspect = static_cast<f32>(EGG::Screen::GetSizeXMax()) /
                 static_cast<f32>(EGG::Screen::GetSizeYMax());
    f32 scale = 1.0f;
    f32 h = scale * (near * pFrustum->GetTanFovy());
    f32 w = h * aspect;

    nw4r::math::VEC3 edges[4];
    edges[0] = nw4r::math::VEC3(-w, 0.0f, -near);
    edges[1] = nw4r::math::VEC3(0.0f, h, -near);
    edges[2] = nw4r::math::VEC3(w, 0.0f, -near);
    edges[3] = nw4r::math::VEC3(0.0f, -h, -near);

    for (int i = 0; i < 4; i++) {
        nw4r::math::VEC3Normalize(&edges[i], &edges[i]);
        pClipper->mLocalEdges[i] = edges[i];
        nw4r::math::VEC3TransformNormal(&pClipper->mEdges[i],
                                        &pCamera->GetWorldMtx(),
                                        &pClipper->mLocalEdges[i]);
    }

    pClipper->mLocalNormals[0] =
        nw4r::math::VEC3(-edges[0].z, 0.0f, edges[0].x);
    pClipper->mLocalNormals[1] =
        nw4r::math::VEC3(0.0f, edges[1].z, -edges[1].y);
    pClipper->mLocalNormals[2] =
        nw4r::math::VEC3(edges[2].z, 0.0f, -edges[2].x);
    pClipper->mLocalNormals[3] =
        nw4r::math::VEC3(0.0f, -edges[3].z, edges[3].y);

    for (int i = 0; i < 4; i++) {
        nw4r::math::VEC3Normalize(&pClipper->mLocalNormals[i],
                                  &pClipper->mLocalNormals[i]);
        nw4r::math::VEC3TransformNormal(&pClipper->mNormals[i],
                                        &pCamera->GetWorldMtx(),
                                        &pClipper->mLocalNormals[i]);
    }

    pClipper->mOrigin = pCamera->GetPosition();
}

/**
 * @brief Tests whether a sphere is at least partly between the side planes
 * @details The near plane and the far plane do not count.
 */
extern "C" BOOL RPUtlDrawIsInView(const RPUtlLytClipper* pClipper,
                                  const nw4r::math::VEC3* pPos, f32 radius) {
    nw4r::math::VEC3 delta;
    nw4r::math::VEC3Sub(&delta, pPos, &pClipper->mOrigin);

    for (int i = 0; i < 4; i++) {
        if (delta.x * pClipper->mNormals[i].x +
                delta.y * pClipper->mNormals[i].y +
                delta.z * pClipper->mNormals[i].z <
            -radius) {
            return FALSE;
        }
    }

    return TRUE;
}
