// Kinext - Frutiger Aero sahne parcalari: parlak gokyuzu, gunes isiltisi, baloncuklar, parlak balon ve cam bloklar.
// Oyun icindeki 3D sahneler bu tarzi kullanir (menuler Frutiger Metro).
#pragma once
#include "r3d.hpp"
#include <cmath>

namespace aero {

// Saydam cizimler hedef dokunun alfa kanalini dusurmesin (sahne dokusu ekrana harmanlanarak
// basildigi icin, aksi halde isiltilar ve baloncuklar koyu lekeler gibi gorunur)
inline void beginKeepAlpha() {
    rlDrawRenderBatchActive();
    rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ONE, RL_ONE, RL_FUNC_ADD, RL_FUNC_ADD);
    rlSetBlendMode(RL_BLEND_CUSTOM_SEPARATE);
}
inline void endKeepAlpha() { rlDrawRenderBatchActive(); rlSetBlendMode(RL_BLEND_ALPHA); }

// Masmavi gok: ustte koyu mavi, ufka dogru acik camgobegi; sag ustte gunes isiltisi ve donen huzmeler.
// Hepsi opak renklerle (gok rengiyle onceden karistirilmis) cizilir: saydamlik birikip koyulasmaz.
inline Color skyAt(float y) {
    float t = std::clamp(y / 720.f, 0.f, 1.f);
    return { static_cast<unsigned char>(28 + (178 - 28) * t), static_cast<unsigned char>(118 + (230 - 118) * t), static_cast<unsigned char>(226 + (255 - 226) * t), 255 };
}
inline Color mixWhite(Color c, float k) {
    k = std::clamp(k, 0.f, 1.f);
    return { static_cast<unsigned char>(c.r + (255 - c.r) * k), static_cast<unsigned char>(c.g + (255 - c.g) * k), static_cast<unsigned char>(c.b + (250 - c.b) * k), 255 };
}
inline void sky(float time, float sunX = 1010.f, float sunY = 90.f) {
    DrawRectangleGradientV(0, 0, 1280, 720, skyAt(0), skyAt(720));
    const int SEG = 72;
    const float RG = 420.f;   // isilti yaricapi
    auto glow = [&](float r) { float f = 1.f - r / RG; return f > 0 ? f * f * 0.75f : 0.f; };
    auto vtx = [&](float a, float r, float extra) {
        float x = sunX + std::cos(a) * r, y = sunY + std::sin(a) * r;
        Color c = mixWhite(skyAt(y), glow(r) + extra);
        rlColor4ub(c.r, c.g, c.b, 255); rlVertex2f(x, y);
    };
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    const float rings[] = { 0, 40, 46, 70, 110, 170, 250, 330, RG };
    for (int k = 0; k + 1 < 9; ++k) {
        float r0 = rings[k], r1 = rings[k + 1];
        rlCheckRenderBatchLimit(SEG * 6);
        rlBegin(RL_TRIANGLES);
        for (int i = 0; i < SEG; ++i) {
            float a0 = 2 * PI * i / SEG, a1 = 2 * PI * (i + 1) / SEG;
            // huzmeler: aci boyunca yavasca donen parlak seritler
            auto ray = [&](float a, float r) { float s = std::sin((a - time * 0.05f) * 10.f); return (s > 0.75f && r > 40) ? 0.12f * (1.f - r / RG) : 0.f; };
            float e00 = (r0 <= 40 ? 1.f : ray(a0, r0)), e01 = (r0 <= 40 ? 1.f : ray(a1, r0));
            float e10 = (r1 <= 40 ? 1.f : ray(a0, r1)), e11 = (r1 <= 40 ? 1.f : ray(a1, r1));
            vtx(a0, r0, e00); vtx(a1, r1, e11); vtx(a1, r0, e01);
            vtx(a0, r0, e00); vtx(a0, r1, e10); vtx(a1, r1, e11);
        }
        rlEnd();
    }
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
}

// Yumusak, kabarik bulut (birkac top)
inline void cloud(Vector3 c, float s) {
    const Vector3 o[] = { {0, 0, 0}, {1.1f, -0.25f, 0.2f}, {-1.1f, -0.3f, 0.1f}, {0.5f, 0.45f, -0.1f}, {-0.45f, 0.35f, 0.2f}, {2.f, -0.5f, 0}, {-1.9f, -0.55f, 0} };
    const float r[] = { 1.2f, 0.95f, 0.9f, 0.85f, 0.8f, 0.6f, 0.55f };
    for (int i = 0; i < 7; ++i) r3d::ballLo({ c.x + o[i].x * s, c.y + o[i].y * s, c.z + o[i].z * s }, r[i] * s, { 255, 255, 255, 255 });
}

// Parlak lateks balon: govde, tepe parlamasi, dugum ve kivrimli ip
inline void balloon(Vector3 p, float R, Color col, float wobble, float time) {
    r3d::draw(r3d::sphere(), r3d::trs(p, { R, R * 1.18f, R }), col, 1.6f);
    // alt uca dogru incelen bolum
    r3d::draw(r3d::sphere(), r3d::trs({ p.x, p.y - R * 0.72f, p.z }, { R * 0.55f, R * 0.5f, R * 0.55f }), col, 1.f);
    // parlama lekeleri (Aero'nun cam parlakligi)
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    r3d::outlineSuspended() = true;
    Vector3 h = { p.x - R * 0.38f, p.y + R * 0.45f, p.z - R * 0.62f };
    r3d::draw(r3d::sphereLo(), r3d::trs(h, { R * 0.2f, R * 0.32f, R * 0.12f }, MatrixRotateZ(0.5f)), { 255, 255, 255, 210 });
    r3d::draw(r3d::sphereLo(), r3d::trs({ p.x + R * 0.3f, p.y - R * 0.35f, p.z - R * 0.8f }, { R * 0.08f, R * 0.08f, R * 0.05f }), { 255, 255, 255, 150 });
    r3d::outlineSuspended() = false;
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    Vector3 knot = { p.x, p.y - R * 1.22f, p.z };
    r3d::ballLo(knot, R * 0.13f, col);
    Vector3 prev = { knot.x, knot.y - R * 0.1f, knot.z };
    for (int i = 1; i <= 8; ++i) {
        float t = i / 8.f;
        Vector3 q = { knot.x + std::sin(t * 7.f + wobble + time * 2.f) * 0.035f, knot.y - R * 0.1f - t * 0.55f, knot.z };
        DrawLine3D(prev, q, { 255, 255, 255, 220 });
        prev = q;
    }
}

// Yuzen sabun baloncugu: neredeyse saydam, gokkusagi kenarli
inline void bubble(Vector3 p, float r) {
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    r3d::outlineSuspended() = true;
    r3d::draw(r3d::sphereLo(), r3d::trs(p, { r, r, r }), { 200, 235, 255, 50 }, 1.5f);
    r3d::draw(r3d::sphereLo(), r3d::trs({ p.x - r * 0.35f, p.y + r * 0.4f, p.z - r * 0.7f }, { r * 0.22f, r * 0.14f, r * 0.08f }), { 255, 255, 255, 200 });
    r3d::outlineSuspended() = false;
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}

// Parlak, yari saydam cam/jole blok: ici renkli cekirdek, ustte isik seridi
inline void glassBlock(Vector3 c, Vector3 size, Color col, bool dim = false) {
    Color core = dim ? Color{ 140, 150, 165, 255 } : col;
    r3d::cube(c, { size.x * 0.7f, size.y * 0.7f, size.z * 0.7f }, core, 0, 1.2f);
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    r3d::outlineSuspended() = true;
    Color shell = dim ? Color{ 200, 205, 215, 110 } : Color{ static_cast<unsigned char>((col.r + 255) / 2), static_cast<unsigned char>((col.g + 255) / 2), static_cast<unsigned char>((col.b + 255) / 2), 120 };
    r3d::cube(c, size, shell, 0, 2.f);
    r3d::cube({ c.x, c.y + size.y * 0.5f + 0.005f, c.z - size.z * 0.15f }, { size.x * 0.86f, 0.012f, size.z * 0.4f }, { 255, 255, 255, 170 });
    r3d::cube({ c.x - size.x * 0.32f, c.y + size.y * 0.1f, c.z - size.z * 0.5f - 0.005f }, { size.x * 0.12f, size.y * 0.6f, 0.01f }, { 255, 255, 255, 120 });
    r3d::outlineSuspended() = false;
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}

} // namespace aero
