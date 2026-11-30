// Kinext - 3D maskotlar
// Kameradan gelen 2D iskelet, oyun dunyasinda dikey bir duzleme yerlestirilir (Kinect Sports'taki
// gibi kamera genelde oyuncunun arkasindadir). Hazir maskotlar 3D sekillerden kurulur; kullanicinin
// PNG karakterleri ayni duzlemde dokulu parcalar olarak cizilir.
#pragma once
#include "avatar.hpp"
#include "r3d.hpp"
#include <array>
#include <random>
#include <string>

struct Body3 {
    std::array<Vector3, JOINT_COUNT> j{};
    bool valid = false;
    Vector3 right{ -1, 0, 0 }, up{ 0, 1, 0 }, fwd{ 0, 0, 1 };
    float torso = 0.55f;   // metre
    Vector3 operator[](Joint k) const { return j[k]; }
};

// norm: 0-1 aynali iskelet. root: kalcanin zemindeki izdusumu. right: ekranda saga dogru dunya yonu,
// fwd: maskotun baktigi yon. torsoM: govde boyu (metre). Ayaklar zemine oturtulur.
inline Body3 toWorld(const Skeleton& norm, Vector3 root, Vector3 right, Vector3 fwd, float torsoM = 0.5f, float lift = 0.f) {
    Body3 b;
    b.right = Vector3Normalize(right); b.fwd = Vector3Normalize(fwd); b.torso = torsoM;
    Skeleton s = completeBody(toPixels(norm));
    if (!s.valid) return b;
    float scale = torsoM / (std::max)(s.torso(), 1.f);
    Vector2 hip = jv(s, HipCenter);
    float footY = (std::max)(s[FootLeft].y, s[FootRight].y);
    float hipH = (footY - hip.y) * scale + 0.05f + lift;
    for (int k = 0; k < JOINT_COUNT; ++k) {
        float x = (s.joints[k].x - hip.x) * scale, y = hipH + (hip.y - s.joints[k].y) * scale;
        b.j[k] = Vector3Add(root, Vector3Add(Vector3Scale(b.right, x), { 0, y, 0 }));
    }
    // eller ve dirsekler govdenin biraz onunde: arkadan bakinca kollar govdenin icinde kaybolmasin
    for (Joint k : { HandLeft, HandRight, WristLeft, WristRight }) b.j[k] = Vector3Add(b.j[k], Vector3Scale(b.fwd, 0.08f));
    for (Joint k : { ElbowLeft, ElbowRight }) b.j[k] = Vector3Add(b.j[k], Vector3Scale(b.fwd, 0.04f));
    b.valid = true;
    return b;
}

// Bekleme durusu (oyuncu gorunmezken)
inline Body3 idleBody3(Vector3 root, Vector3 right, Vector3 fwd, float time, float torsoM = 0.5f) {
    Skeleton n = idleBody(0.5f * VW, 0.55f * VH, 100.f, time);
    for (auto& j : n.joints) { j.x /= VW; j.y /= VH; }
    // el sallamayi kapat: kollar yanda
    return toWorld(n, root, right, fwd, torsoM);
}

namespace avatar3d {

inline Matrix basis(Vector3 r, Vector3 u, Vector3 f) {
    Matrix m = MatrixIdentity();
    m.m0 = r.x; m.m1 = r.y; m.m2 = r.z;
    m.m4 = u.x; m.m5 = u.y; m.m6 = u.z;
    m.m8 = f.x; m.m9 = f.y; m.m10 = f.z;
    return m;
}

// Govde yonleri: yukari (kalcadan omuza), sag, ileri
inline void frame(const Body3& b, Vector3& r, Vector3& u, Vector3& f) {
    u = Vector3Normalize(Vector3Subtract(b[ShoulderCenter], b[HipCenter]));
    f = b.fwd;
    r = Vector3Normalize(Vector3CrossProduct(u, f));
    if (Vector3DotProduct(r, b.right) < 0) r = Vector3Negate(r);
    f = Vector3Normalize(Vector3CrossProduct(r, u));
    if (Vector3DotProduct(f, b.fwd) < 0) f = Vector3Negate(f);
}

inline Color darker(Color c, float k) { return { static_cast<unsigned char>(c.r * k), static_cast<unsigned char>(c.g * k), static_cast<unsigned char>(c.b * k), c.a }; }

inline void drawCustom3D(const Body3& b, const CustomCharacter& ch, Vector3 eye) {
    Vector3 r, u, f; frame(b, r, u, f);
    // kamera karakterin arkasindaysa arka yuz resimleri (varsa) kullanilir
    bool fromBack = Vector3DotProduct(Vector3Subtract(eye, b[HipCenter]), b.fwd) < 0;
    std::vector<std::tuple<const char*, bool, Vector3, Vector3>> plan;
    customPartPlan<Vector3>([&](Joint k) { return b[k]; }, Vector3Add, Vector3Subtract, Vector3Scale,
                            [](Vector3 v) { float l = Vector3Length(v); return l < 1e-5f ? Vector3{ 0, -1, 0 } : Vector3Scale(v, 1.f / l); },
                            b.torso, u, plan);
    // arkadan bakarken kollar govdenin arkasinda kalmasin: once govde/bas, sonra uzuvlar
    if (fromBack) std::stable_sort(plan.begin(), plan.end(), [](auto& x, auto& y) {
        auto rank = [](const char* p) { std::string s = p; return (s == "torso" || s == "head") ? 0 : 1; };
        return rank(std::get<0>(x)) < rank(std::get<0>(y)); });
    for (auto& [part, left, a, bb] : plan) {
        std::string name = part;
        const Texture2D* tx = nullptr;
        if (fromBack && (name == "head" || name == "torso")) tx = ch.get(name + "_back");
        if (!tx) tx = ch.get(name, left);
        if (!tx || tx->id == 0) continue;
        bool hasLeft = left && ch.get(name, true) != ch.get(name, false);
        Vector3 d = Vector3Subtract(bb, a);
        float len = Vector3Length(d);
        if (len < 1e-4f) continue;
        float H = len / 0.8f, W = tx->width * H / tx->height;
        Vector3 dn = Vector3Scale(d, 1.f / len);
        Vector3 side = Vector3Normalize(Vector3CrossProduct(dn, f));
        if (Vector3DotProduct(side, r) < 0) side = Vector3Negate(side);
        Vector3 top = Vector3Subtract(a, Vector3Scale(dn, H * 0.1f)), bot = Vector3Add(bb, Vector3Scale(dn, H * 0.1f));
        Vector3 hw = Vector3Scale(side, W / 2);
        // resmin solu ekranin soluna gelsin (karakter bize bakiyor varsayimi)
        r3d::texQuad(*tx, Vector3Subtract(top, hw), Vector3Add(top, hw), Vector3Add(bot, hw), Vector3Subtract(bot, hw), WHITE, left && !hasLeft);
    }
}

} // namespace avatar3d

inline void drawPlayerHuman3D(const Body3& b);   // asagida: oyuncunun insan avatari

// Maskotu 3D ciz. Golgeler ayrica drawAvatarShadow ile (opak cizimlerden sonra) cizilir.
inline void drawAvatar3D(const Body3& b, int id, Color accent, Vector3 eye) {
    using namespace avatar3d;
    if (!b.valid) return;
    if (id == AVATAR_HUMAN) { drawPlayerHuman3D(b); return; }
    if (const CustomCharacter* ch = customAvatar(id)) { drawCustom3D(b, *ch, eye); return; }
    id = std::clamp(id, 0, AVATAR_COUNT - 1);
    AvatarLook L = lookFor(id, accent);
    Vector3 r, u, f; frame(b, r, u, f);
    const float t = b.torso;
    const float spec = id == AVATAR_ROBO ? 1.0f : id == AVATAR_ASTRO ? 0.6f : 0.15f;

    // --- bacaklar ve ayaklar ---
    for (int side = 0; side < 2; ++side) {
        Joint hi = side ? HipRight : HipLeft, kn = side ? KneeRight : KneeLeft, an = side ? AnkleRight : AnkleLeft;
        r3d::capsule(b[hi], b[kn], t * 0.15f, L.limbDark, spec);
        r3d::capsule(b[kn], b[an], t * 0.13f, L.limbDark, spec);
        if (id == AVATAR_ROBO) r3d::ball(b[kn], t * 0.17f, L.foot, spec);
        Vector3 foot = Vector3Add(b[an], Vector3Add(Vector3Scale(f, t * 0.12f), { 0, -t * 0.06f, 0 }));
        r3d::ellipsoid(foot, { t * 0.17f, t * 0.11f, t * 0.27f }, L.foot, basis(r, { 0, 1, 0 }, Vector3Normalize({ f.x, 0, f.z })), spec);
    }

    // --- govde ---
    Vector3 sc = b[ShoulderCenter], hc = b[HipCenter];
    float shoulderW = Vector3Distance(b[ShoulderLeft], b[ShoulderRight]);
    Vector3 mid = Vector3Lerp(sc, hc, 0.5f);
    Matrix R = basis(r, u, f);
    float len = Vector3Distance(sc, hc);
    if (id == AVATAR_ROBO) {
        r3d::cubeRot(mid, { shoulderW * 1.25f, len * 1.1f, t * 0.42f }, R, L.body, spec);
        r3d::cubeRot(Vector3Add(mid, Vector3Scale(f, t * 0.21f)), { shoulderW * 0.7f, len * 0.5f, t * 0.04f }, R, L.belly, spec);
        r3d::ball(Vector3Add(Vector3Lerp(sc, hc, 0.4f), Vector3Scale(f, t * 0.24f)), t * 0.08f, accent, 1.f);
        r3d::cubeRot(Vector3Add(mid, Vector3Scale(f, -t * 0.24f)), { shoulderW * 0.8f, len * 0.7f, t * 0.12f }, R, L.limbDark, spec);   // sirt paneli
        for (int i = 0; i < 3; ++i)   // havalandirma cizgileri
            r3d::cubeRot(Vector3Add(Vector3Add(mid, Vector3Scale(u, (i - 1) * len * 0.18f)), Vector3Scale(f, -t * 0.31f)), { shoulderW * 0.6f, t * 0.03f, t * 0.02f }, R, accent);
    } else {
        r3d::ellipsoid(mid, { shoulderW * 0.68f, len * 0.68f, t * 0.27f }, R, L.body, spec);
        if (id == AVATAR_POFI) {
            r3d::ellipsoid(Vector3Add(Vector3Lerp(sc, hc, 0.58f), Vector3Scale(f, t * 0.12f)), { shoulderW * 0.42f, len * 0.42f, t * 0.17f }, R, L.belly, spec);
            // kuyruk: kalcanin arkasindan yukari kivrilan
            Vector3 p = Vector3Add(hc, Vector3Scale(f, -t * 0.25f));
            for (int i = 0; i < 6; ++i) {
                float a = i * 0.32f;
                Vector3 q = Vector3Add(p, Vector3Add(Vector3Scale(f, -t * 0.16f * std::cos(a)), Vector3Scale(u, t * 0.16f * i)));
                r3d::ball(q, t * (0.13f + 0.02f * i), i == 5 ? L.belly : L.limb, spec);
            }
        } else {   // Astro: sirt cantasi ve vurgu serit
            r3d::cubeRot(Vector3Add(Vector3Lerp(sc, hc, 0.4f), Vector3Scale(f, -t * 0.34f)), { shoulderW * 0.95f, len * 0.85f, t * 0.3f }, R, L.limbDark, spec);
            r3d::cubeRot(Vector3Add(Vector3Lerp(sc, hc, 0.25f), Vector3Scale(f, -t * 0.5f)), { shoulderW * 0.6f, t * 0.08f, t * 0.04f }, R, accent);
            r3d::rod(Vector3Add(Vector3Lerp(sc, hc, 0.85f), Vector3Scale(r, -shoulderW * 0.62f)), Vector3Add(Vector3Lerp(sc, hc, 0.85f), Vector3Scale(r, shoulderW * 0.62f)), t * 0.06f, accent);
            r3d::cubeRot(Vector3Add(Vector3Lerp(sc, hc, 0.38f), Vector3Scale(f, t * 0.27f)), { shoulderW * 0.45f, len * 0.25f, t * 0.06f }, R, L.limbDark, spec);
        }
    }

    // --- boyun ve bas ---
    Vector3 neckTop = Vector3Add(sc, Vector3Scale(u, t * 0.2f));
    r3d::rod(sc, neckTop, t * 0.1f, L.limbDark);
    float hr = t * (id == AVATAR_ROBO ? 0.38f : 0.42f);
    Vector3 hp = Vector3Add(neckTop, Vector3Scale(u, hr * 0.9f));
    Matrix HR = basis(r, u, f);
    if (id == AVATAR_ROBO) {
        r3d::cubeRot(hp, { hr * 2.2f, hr * 1.9f, hr * 1.9f }, HR, L.head, spec);
        r3d::cubeRot(Vector3Add(hp, Vector3Scale(f, hr * 0.92f)), { hr * 1.7f, hr * 0.8f, hr * 0.12f }, HR, { 30, 40, 55, 255 }, 1.f);
        for (float sx : { -1.f, 1.f })
            r3d::ball(Vector3Add(Vector3Add(hp, Vector3Scale(f, hr * 1.0f)), Vector3Scale(r, sx * hr * 0.42f)), hr * 0.16f, { 90, 230, 255, 255 }, 1.f);
        Vector3 top = Vector3Add(hp, Vector3Scale(u, hr * 0.95f));
        r3d::rod(top, Vector3Add(top, Vector3Scale(u, t * 0.25f)), t * 0.025f, L.limbDark);
        r3d::ball(Vector3Add(top, Vector3Scale(u, t * 0.28f)), t * 0.06f, accent, 1.f);
        for (float sx : { -1.f, 1.f }) r3d::rod(Vector3Add(hp, Vector3Scale(r, sx * hr * 1.1f)), Vector3Add(hp, Vector3Scale(r, sx * hr * 1.25f)), hr * 0.3f, L.limbDark);   // kulaklik
    } else if (id == AVATAR_POFI) {
        r3d::ball(hp, hr, L.head, spec);
        for (float sx : { -1.f, 1.f }) {   // kulaklar
            Vector3 base = Vector3Add(Vector3Add(hp, Vector3Scale(u, hr * 0.7f)), Vector3Scale(r, sx * hr * 0.55f));
            Vector3 dir = Vector3Normalize(Vector3Add(u, Vector3Scale(r, sx * 0.35f)));
            r3d::ellipsoid(Vector3Add(base, Vector3Scale(dir, hr * 0.3f)), { hr * 0.3f, hr * 0.5f, hr * 0.14f }, r3d::alignY(dir), L.limbDark, spec);
        }
        for (float sx : { -1.f, 1.f }) {
            // goz: kafa yuzeyinin uzerinde (yuzeye dik yerlestirilir)
            Vector3 dir = Vector3Normalize(Vector3Add(Vector3Add(Vector3Scale(f, 0.86f), Vector3Scale(r, sx * 0.4f)), Vector3Scale(u, 0.18f)));
            Vector3 e = Vector3Add(hp, Vector3Scale(dir, hr * 0.92f));
            r3d::ball(e, hr * 0.24f, WHITE, 0.5f);
            r3d::ball(Vector3Add(e, Vector3Scale(dir, hr * 0.16f)), hr * 0.13f, { 40, 30, 30, 255 }, 1.f);
            r3d::ballLo(Vector3Add(Vector3Add(e, Vector3Scale(dir, hr * 0.27f)), Vector3Scale(u, hr * 0.05f)), hr * 0.04f, WHITE);
        }
        r3d::ellipsoid(Vector3Add(Vector3Add(hp, Vector3Scale(f, hr * 0.75f)), Vector3Scale(u, -hr * 0.3f)), { hr * 0.42f, hr * 0.3f, hr * 0.3f }, HR, L.belly);
        r3d::ball(Vector3Add(Vector3Add(hp, Vector3Scale(f, hr * 1.02f)), Vector3Scale(u, -hr * 0.18f)), hr * 0.09f, { 90, 45, 30, 255 }, 1.f);
    } else {   // Astro: kask
        r3d::ball(hp, hr * 1.12f, L.head, 1.f);
        r3d::ellipsoid(Vector3Add(hp, Vector3Scale(f, hr * 0.62f)), { hr * 0.8f, hr * 0.62f, hr * 0.55f }, HR, { 25, 35, 60, 255 }, 1.5f);
        r3d::rod(Vector3Add(hp, Vector3Scale(u, -hr * 0.95f)), Vector3Add(hp, Vector3Scale(u, -hr * 0.75f)), hr * 0.85f, accent);
    }

    // --- kollar ---
    for (int side = 0; side < 2; ++side) {
        Joint sh = side ? ShoulderRight : ShoulderLeft, el = side ? ElbowRight : ElbowLeft;
        Joint wr = side ? WristRight : WristLeft, ha = side ? HandRight : HandLeft;
        r3d::capsule(b[sh], b[el], t * 0.12f, L.limb, spec);
        r3d::capsule(b[el], b[wr], t * 0.105f, L.limb, spec);
        if (id == AVATAR_ROBO) r3d::ball(b[el], t * 0.14f, L.limbDark, spec);
        if (id == AVATAR_ASTRO) r3d::rod(Vector3Lerp(b[el], b[wr], 0.75f), b[wr], t * 0.13f, accent);
        r3d::ball(b[ha], t * 0.15f, L.hand, spec);
    }
}

inline void drawAvatarShadow(const Body3& b, float groundY = 0.f) {
    if (!b.valid) return;
    r3d::shadow({ b[HipCenter].x, 0, b[HipCenter].z }, b.torso * 0.9f, 0.3f, groundY);
    for (Joint k : { FootLeft, FootRight }) r3d::shadow({ b[k].x, 0, b[k].z }, b.torso * 0.3f, 0.3f, groundY);
}

// ============================================================================
// Kinext insan avatarlari (prototip): iri bas, ifadeli yuz, sac ve kiyafet secenekleri
// ============================================================================
struct HumanLook {
    Color skin{ 241, 194, 160, 255 }, hair{ 60, 40, 30, 255 }, top{ 70, 130, 220, 255 }, top2{ 255, 255, 255, 255 };
    Color bottom{ 50, 70, 110, 255 }, shoes{ 240, 240, 240, 255 }, eyes{ 70, 45, 30, 255 };
    int hairStyle = 0;    // 0 kisa, 1 uzun, 2 dikenli, 3 topuz, 4 kivircik, 5 kel
    int topStyle = 0;     // 0 tisort, 1 kapusonlu, 2 gomlek
    int bottomStyle = 0;  // 0 pantolon, 1 etek, 2 sort
    bool glasses = false, beard = false;
};

// ---------------- avatar ayarlari: secenek numaralari + renk paletleri ----------------
namespace avatarcfg {
inline const Color SKIN[] = { {255, 224, 196, 255}, {245, 205, 175, 255}, {234, 184, 146, 255}, {214, 158, 118, 255},
                              {186, 128, 92, 255}, {150, 98, 68, 255}, {118, 76, 52, 255}, {86, 56, 40, 255} };
inline const Color HAIR[] = { {28, 24, 24, 255}, {70, 45, 30, 255}, {120, 75, 40, 255}, {200, 150, 80, 255}, {240, 210, 140, 255},
                              {170, 60, 40, 255}, {200, 200, 205, 255}, {240, 110, 170, 255}, {80, 140, 230, 255}, {110, 200, 130, 255} };
inline const Color EYES[] = { {70, 45, 30, 255}, {40, 30, 25, 255}, {60, 120, 200, 255}, {60, 140, 90, 255}, {140, 110, 60, 255}, {110, 110, 130, 255} };
inline const Color CLOTH[] = { {245, 245, 245, 255}, {35, 35, 40, 255}, {230, 60, 70, 255}, {250, 150, 40, 255}, {250, 210, 60, 255}, {90, 190, 110, 255},
                               {40, 150, 120, 255}, {70, 130, 220, 255}, {50, 70, 120, 255}, {140, 80, 210, 255}, {240, 120, 170, 255}, {150, 110, 80, 255} };
inline const Color DENIM[] = { {50, 70, 110, 255}, {70, 100, 150, 255}, {35, 35, 45, 255}, {200, 195, 185, 255}, {120, 120, 125, 255},
                               {110, 80, 55, 255}, {80, 110, 70, 255}, {180, 60, 70, 255}, {230, 230, 230, 255}, {240, 150, 180, 255} };
template <class T, size_t N> constexpr int count(const T (&)[N]) { return static_cast<int>(N); }

// Oyuncunun karakteri: model, baslik, pelerin, boy
enum Field { F_CHAR, F_HEADGEAR, F_CAPE, F_HEIGHT, F_COUNT };
inline int optionCount(int f) {
    switch (f) { case F_CHAR: return 6; case F_HEIGHT: return 3; default: return 2; }
}
struct Config {
    int v[F_COUNT] = { 0, 1, 1, 1 };
    // eski (kodla cizilen) insan avatari: model dosyalari yoksa yedek olarak
    HumanLook look() const { return legacyLook(); }
    HumanLook legacyLook() const {
        int lv[11] = { 1, v[F_CHAR] % 6, 1, 0, 0, 7, 0, 0, 0, 0, 0 };
        HumanLook L;
        L.skin = SKIN[lv[0]];
        L.hairStyle = lv[1];
        L.hair = HAIR[lv[2]];
        L.eyes = EYES[lv[3]];
        L.topStyle = lv[4];
        L.top = CLOTH[lv[5]];
        // desen/yaka rengi: ana renge zit
        int lum = L.top.r * 3 + L.top.g * 6 + L.top.b;
        L.top2 = lum > 1500 ? Color{ 40, 40, 50, 255 } : Color{ 250, 250, 250, 255 };
        L.bottomStyle = lv[6];
        L.bottom = DENIM[lv[7]];
        L.shoes = CLOTH[lv[8]];
        return L;
    }
    std::string save() const { std::string s; for (int i = 0; i < F_COUNT; ++i) { if (i) s += ','; s += std::to_string(v[i]); } return s; }
    void load(const std::string& s) {
        size_t p = 0; int i = 0;
        while (i < F_COUNT && p <= s.size()) {
            size_t c = s.find(',', p);
            std::string tok = s.substr(p, c == std::string::npos ? std::string::npos : c - p);
            try { v[i] = std::clamp(std::stoi(tok), 0, optionCount(i) - 1); } catch (...) {}
            ++i; if (c == std::string::npos) break; p = c + 1;
        }
    }
    void randomize(unsigned seed) {
        std::mt19937 r(seed);
        for (int i = 0; i < F_COUNT; ++i) v[i] = static_cast<int>(r() % optionCount(i));
        v[F_HEADGEAR] = r() % 3 != 0; v[F_CAPE] = r() % 3 != 0;
    }
};
inline Config& player() { static Config c; return c; }
} // namespace avatarcfg

namespace human3d {
using namespace avatar3d;
inline Vector3 P(Vector3 o, Vector3 r, Vector3 u, Vector3 f, float x, float y, float z) {
    return Vector3Add(o, Vector3Add(Vector3Scale(r, x), Vector3Add(Vector3Scale(u, y), Vector3Scale(f, z))));
}
inline const r3d::Mesh3& cone() { static r3d::Mesh3 m = r3d::makeLathe({ { 0.f, 0.f }, { 1.f, 0.f }, { 0.f, 1.f } }, 14); return m; }
inline const r3d::Mesh3& sphereHi() { static r3d::Mesh3 m = r3d::makeSphere(28, 18); return m; }
// Govde: belde dar, omuzda genis; 0 (bel) .. 1 (omuz) yukseklik
inline const r3d::Mesh3& torsoMesh() {
    static r3d::Mesh3 m = r3d::makeLathe({ { 0.f, -0.02f }, { 0.72f, -0.02f }, { 0.78f, 0.2f }, { 0.86f, 0.55f }, { 0.97f, 0.78f },
                                           { 1.f, 0.88f }, { 0.86f, 0.98f }, { 0.45f, 1.04f }, { 0.f, 1.05f } }, 22);
    return m;
}
// Etek: belde dar, etekte genis
inline const r3d::Mesh3& skirtMesh() {
    static r3d::Mesh3 m = r3d::makeLathe({ { 0.f, 1.f }, { 0.62f, 1.f }, { 0.8f, 0.6f }, { 1.f, 0.f }, { 0.f, 0.f } }, 22);
    return m;
}
inline Color mul(Color c, float k) { return { (unsigned char)std::clamp(c.r * k, 0.f, 255.f), (unsigned char)std::clamp(c.g * k, 0.f, 255.f), (unsigned char)std::clamp(c.b * k, 0.f, 255.f), 255 }; }

// Yuz ve sac: bas merkezi hp, yaricap R; r,u,f bas yonleri (f: yuzun baktigi yon)
inline void head(const HumanLook& L, Vector3 hp, float R, Vector3 r, Vector3 u, Vector3 f, float time) {
    Matrix HR = basis(r, u, f);
    // kafa: hafif yumurta, cene asagida daralir
    r3d::draw(sphereHi(), r3d::trs(hp, { R * 0.92f, R, R * 0.9f }, HR), L.skin, 0.15f);
    r3d::ellipsoid(P(hp, r, u, f, 0, -R * 0.38f, R * 0.12f), { R * 0.62f, R * 0.5f, R * 0.66f }, HR, L.skin, 0.1f);   // yanak/cene
    for (float s : { -1.f, 1.f }) r3d::ellipsoid(P(hp, r, u, f, s * R * 0.9f, -R * 0.05f, -R * 0.05f), { R * 0.14f, R * 0.22f, R * 0.12f }, HR, mul(L.skin, 0.95f));   // kulak
    // gozler: beyaz + renkli iris + parlama; kirpma animasyonu
    float blink = std::fmod(time, 4.2f) < 0.12f ? 0.15f : 1.f;
    for (float s : { -1.f, 1.f }) {
        Vector3 e = P(hp, r, u, f, s * R * 0.33f, R * 0.06f, R * 0.84f);
        r3d::ellipsoid(e, { R * 0.17f, R * 0.21f * blink, R * 0.1f }, HR, { 252, 252, 252, 255 }, 0.4f);
        if (blink > 0.5f) {
            r3d::ellipsoid(P(e, r, u, f, s * -R * 0.02f, -R * 0.02f, R * 0.07f), { R * 0.1f, R * 0.13f, R * 0.05f }, HR, L.eyes, 0.6f);
            r3d::ellipsoid(P(e, r, u, f, s * -R * 0.02f, -R * 0.02f, R * 0.1f), { R * 0.05f, R * 0.07f, R * 0.03f }, HR, { 15, 12, 12, 255 }, 0.8f);
            r3d::ballLo(P(e, r, u, f, s * -R * 0.06f + R * 0.03f, R * 0.06f, R * 0.12f), R * 0.03f, WHITE);
        }
        // kas
        Matrix tilt = MatrixMultiply(MatrixRotateZ(s * 0.18f), HR);
        r3d::cubeRot(P(hp, r, u, f, s * R * 0.34f, R * 0.33f, R * 0.88f), { R * 0.3f, R * 0.07f, R * 0.08f }, tilt, mul(L.hair, 0.9f));
    }
    r3d::ellipsoid(P(hp, r, u, f, 0, -R * 0.14f, R * 0.95f), { R * 0.09f, R * 0.12f, R * 0.08f }, HR, mul(L.skin, 0.92f), 0.2f);   // burun
    // gulumseme: yay boyunca kucuk koyu noktalar + dil/ic agiz
    for (int i = -4; i <= 4; ++i) {
        float a = i / 4.f;
        r3d::ballLo(P(hp, r, u, f, a * R * 0.26f, -R * 0.4f + a * a * R * 0.09f, R * 0.84f - std::fabs(a) * R * 0.06f), R * 0.035f, { 120, 40, 40, 255 });
    }
    r3d::ellipsoid(P(hp, r, u, f, 0, -R * 0.45f, R * 0.79f), { R * 0.11f, R * 0.045f, R * 0.04f }, HR, { 175, 70, 75, 255 });
    for (float s : { -1.f, 1.f }) r3d::ellipsoid(P(hp, r, u, f, s * R * 0.55f, -R * 0.22f, R * 0.7f), { R * 0.13f, R * 0.07f, R * 0.04f }, HR, { 240, 150, 150, 255 });   // yanak pembesi
    if (L.beard) {   // cene boyunca kisa sakal ve biyik, agiz acik kalir
        r3d::ellipsoid(P(hp, r, u, f, 0, -R * 0.62f, R * 0.38f), { R * 0.5f, R * 0.24f, R * 0.42f }, HR, L.hair, 0.1f);
        for (float s : { -1.f, 1.f }) r3d::ellipsoid(P(hp, r, u, f, s * R * 0.13f, -R * 0.29f, R * 0.88f), { R * 0.15f, R * 0.05f, R * 0.05f }, MatrixMultiply(MatrixRotateZ(s * -0.2f), HR), L.hair);
    }
    if (L.glasses) {
        for (float s : { -1.f, 1.f }) {
            Vector3 c = P(hp, r, u, f, s * R * 0.34f, R * 0.05f, R * 0.97f);
            for (int k = 0; k < 12; ++k) {
                float a0 = k * PI / 6, a1 = (k + 1) * PI / 6;
                r3d::rod(P(c, r, u, f, std::cos(a0) * R * 0.22f, std::sin(a0) * R * 0.2f, 0), P(c, r, u, f, std::cos(a1) * R * 0.22f, std::sin(a1) * R * 0.2f, 0), R * 0.025f, { 30, 30, 35, 255 });
            }
        }
        r3d::rod(P(hp, r, u, f, -R * 0.12f, R * 0.08f, R * 0.99f), P(hp, r, u, f, R * 0.12f, R * 0.08f, R * 0.99f), R * 0.025f, { 30, 30, 35, 255 });
    }
    // sac
    Color hc = L.hair;
    switch (L.hairStyle) {
    case 0:   // kisa: basin ust ve arkasini saran kubbe + on percem
        r3d::draw(sphereHi(), r3d::trs(P(hp, r, u, f, 0, R * 0.2f, -R * 0.1f), { R * 0.98f, R * 0.88f, R * 0.95f }, HR), hc, 0.3f);
        for (int i = -2; i <= 2; ++i) r3d::ellipsoid(P(hp, r, u, f, i * R * 0.2f, R * 0.62f - std::abs(i) * R * 0.05f, R * 0.58f), { R * 0.22f, R * 0.2f, R * 0.18f }, MatrixMultiply(MatrixRotateZ(-i * 0.25f), HR), hc, 0.3f);
        break;
    case 1:   // uzun: kubbe + omuza inen arka kisim + yan perceler
        r3d::draw(sphereHi(), r3d::trs(P(hp, r, u, f, 0, R * 0.18f, -R * 0.08f), { R * 1.0f, R * 0.9f, R * 0.97f }, HR), hc, 0.4f);
        r3d::ellipsoid(P(hp, r, u, f, 0, -R * 0.7f, -R * 0.45f), { R * 0.95f, R * 1.1f, R * 0.5f }, HR, hc, 0.4f);
        for (float s : { -1.f, 1.f }) r3d::ellipsoid(P(hp, r, u, f, s * R * 0.78f, -R * 0.45f, R * 0.15f), { R * 0.22f, R * 0.75f, R * 0.32f }, HR, hc, 0.4f);
        r3d::ellipsoid(P(hp, r, u, f, R * 0.15f, R * 0.6f, R * 0.6f), { R * 0.6f, R * 0.22f, R * 0.25f }, MatrixMultiply(MatrixRotateZ(0.3f), HR), hc, 0.4f);
        break;
    case 2:   // dikenli
        r3d::draw(sphereHi(), r3d::trs(P(hp, r, u, f, 0, R * 0.25f, -R * 0.1f), { R * 0.95f, R * 0.8f, R * 0.93f }, HR), hc, 0.3f);
        for (int i = 0; i < 9; ++i) {
            float a = (i - 4) * 0.28f, b = (i % 2) * 0.35f - 0.2f;
            Vector3 dir = Vector3Normalize(P({ 0, 0, 0 }, r, u, f, std::sin(a), 1.f, b));
            Vector3 base = Vector3Add(hp, Vector3Scale(dir, R * 0.7f));
            r3d::draw(cone(), r3d::trs(base, { R * 0.22f, R * 0.65f, R * 0.22f }, r3d::alignY(dir)), hc, 0.3f);
        }
        break;
    case 3:   // topuz
        r3d::draw(sphereHi(), r3d::trs(P(hp, r, u, f, 0, R * 0.16f, -R * 0.08f), { R * 0.98f, R * 0.9f, R * 0.96f }, HR), hc, 0.4f);
        r3d::ball(P(hp, r, u, f, 0, R * 1.0f, -R * 0.35f), R * 0.42f, hc, 0.4f);
        break;
    case 4:   // kivircik: kucuk toplar
        for (int i = 0; i < 26; ++i) {
            float a = i * 2.4f, y = 0.05f + (i % 7) * 0.13f;
            float rr = std::sqrt((std::max)(0.f, 1.f - y * y)) * 0.98f;
            Vector3 q = P(hp, r, u, f, std::cos(a) * rr * R, y * R + R * 0.15f, std::sin(a) * rr * R * (std::sin(a) > 0.3f ? 0.6f : 1.f) - R * 0.1f);
            r3d::ball(q, R * 0.3f, mul(hc, 0.9f + 0.1f * (i % 3)), 0.2f);
        }
        break;
    default: break;   // kel
    }
}
} // namespace human3d

inline void drawHuman3D(const Body3& b, const HumanLook& L, float time) {
    using namespace avatar3d;
    using human3d::P;
    if (!b.valid) return;
    Vector3 r, u, f; frame(b, r, u, f);
    const float t = b.torso;
    Matrix R = basis(r, u, f);
    Vector3 sc = b[ShoulderCenter], hc = b[HipCenter];
    float shoulderW = Vector3Distance(b[ShoulderLeft], b[ShoulderRight]);
    float len = Vector3Distance(sc, hc);
    // bacaklar ve ayakkabilar
    for (int side = 0; side < 2; ++side) {
        Joint hi = side ? HipRight : HipLeft, kn = side ? KneeRight : KneeLeft, an = side ? AnkleRight : AnkleLeft;
        Color thigh = L.bottomStyle == 1 ? L.skin : L.bottom, shin = L.bottomStyle == 0 ? L.bottom : L.skin;
        r3d::limb(b[hi], b[kn], t * 0.17f, t * 0.135f, thigh, 0.1f);
        r3d::limb(b[kn], b[an], t * 0.13f, t * 0.1f, shin, 0.1f);
        if (L.bottomStyle == 2) r3d::limb(Vector3Lerp(b[hi], b[kn], 0.6f), Vector3Lerp(b[hi], b[kn], 0.85f), t * 0.155f, t * 0.15f, L.bottom, 0.1f);   // sort paca
        Vector3 fwd = Vector3Normalize({ f.x, 0, f.z });
        Matrix FR = basis(Vector3Normalize(Vector3CrossProduct({ 0, 1, 0 }, fwd)), { 0, 1, 0 }, fwd);
        Vector3 foot = Vector3Add(b[an], Vector3Add(Vector3Scale(fwd, t * 0.1f), { 0, -t * 0.08f, 0 }));
        r3d::ellipsoid(foot, { t * 0.17f, t * 0.12f, t * 0.3f }, FR, L.shoes, 0.4f);
        r3d::ellipsoid(Vector3Add(foot, { 0, -t * 0.06f, 0 }), { t * 0.18f, t * 0.05f, t * 0.31f }, FR, { 250, 250, 250, 255 }, 0.2f);
    }
    // kalca: pantolon ya da etek
    if (L.bottomStyle == 1) {
        r3d::draw(human3d::skirtMesh(), r3d::trs(Vector3Subtract(hc, Vector3Scale(u, t * 0.55f)), { shoulderW * 0.75f, t * 0.72f, t * 0.4f }, R), L.bottom, 0.2f);
    } else r3d::ellipsoid(Vector3Subtract(hc, Vector3Scale(u, t * 0.02f)), { shoulderW * 0.5f, t * 0.2f, t * 0.24f }, R, L.bottom, 0.1f);
    // govde: ust giyim (belde dar, omuzda genis)
    Vector3 mid = Vector3Lerp(sc, hc, 0.48f);
    Vector3 waist = Vector3Add(hc, Vector3Scale(u, t * 0.05f));
    r3d::draw(human3d::torsoMesh(), r3d::trs(waist, { shoulderW * 0.6f, Vector3Distance(waist, sc) * 1.02f, t * 0.27f }, R), L.top, 0.15f);
    if (L.topStyle == 0) {   // tisort: gogus seridi ve yaka
        Vector3 band = Vector3Add(waist, Vector3Scale(u, Vector3Distance(waist, sc) * 0.62f));
        r3d::draw(human3d::torsoMesh(), r3d::trs(band, { shoulderW * 0.6f * 1.02f, Vector3Distance(waist, sc) * 0.12f, t * 0.27f * 1.04f }, R), L.top2, 0.15f);
        r3d::limb(P(sc, r, u, f, -t * 0.1f, t * 0.02f, t * 0.12f), P(sc, r, u, f, t * 0.1f, t * 0.02f, t * 0.12f), t * 0.035f, t * 0.035f, human3d::mul(L.top, 0.8f));
    } else if (L.topStyle == 1) {   // kapusonlu: arkada kapuson, onde fermuar ve cep
        r3d::ellipsoid(P(sc, r, u, f, 0, t * 0.12f, -t * 0.28f), { shoulderW * 0.45f, t * 0.26f, t * 0.2f }, R, human3d::mul(L.top, 0.85f), 0.1f);
        r3d::rod(P(sc, r, u, f, 0, -t * 0.05f, t * 0.3f), P(hc, r, u, f, 0, t * 0.1f, t * 0.3f), t * 0.02f, L.top2);
        r3d::ellipsoid(P(Vector3Lerp(sc, hc, 0.75f), r, u, f, 0, 0, t * 0.27f), { shoulderW * 0.4f, t * 0.12f, t * 0.06f }, R, human3d::mul(L.top, 0.85f));
    } else {   // gomlek: yaka ve dugmeler
        for (float s : { -1.f, 1.f }) r3d::cubeRot(P(sc, r, u, f, s * t * 0.1f, -t * 0.02f, t * 0.24f), { t * 0.18f, t * 0.12f, t * 0.04f }, MatrixMultiply(MatrixRotateZ(s * 0.6f), R), L.top2);
        for (int i = 0; i < 4; ++i) r3d::ballLo(P(Vector3Lerp(sc, hc, 0.2f + i * 0.2f), r, u, f, 0, 0, t * 0.32f), t * 0.025f, L.top2);
    }
    // boyun ve bas (iri bas: sevimli oranlar)
    Vector3 neckTop = Vector3Add(sc, Vector3Scale(u, t * 0.18f));
    r3d::limb(Vector3Subtract(sc, Vector3Scale(u, t * 0.05f)), neckTop, t * 0.12f, t * 0.11f, L.skin, 0.1f);
    float hr = t * 0.62f;
    Vector3 hp = Vector3Add(neckTop, Vector3Scale(u, hr * 0.85f));
    human3d::head(L, hp, hr, r, u, f, time);
    // kollar: kol ustu kiyafet, on kol ten (gomlek/kapusonluda uzun kol)
    for (int side = 0; side < 2; ++side) {
        Joint sh = side ? ShoulderRight : ShoulderLeft, el = side ? ElbowRight : ElbowLeft;
        Joint wr = side ? WristRight : WristLeft, ha = side ? HandRight : HandLeft;
        bool longSleeve = L.topStyle != 0;
        r3d::limb(b[sh], b[el], t * 0.14f, t * 0.115f, longSleeve ? L.top : L.skin, 0.15f);
        r3d::limb(b[el], b[wr], t * 0.11f, t * 0.085f, longSleeve ? L.top : L.skin, 0.12f);
        if (!longSleeve) r3d::limb(b[sh], Vector3Lerp(b[sh], b[el], 0.55f), t * 0.165f, t * 0.15f, L.top, 0.15f);   // kisa kol
        // el: avuc + basparmak
        Vector3 d = Vector3Normalize(Vector3Subtract(b[ha], b[wr]));
        r3d::ellipsoid(b[ha], { t * 0.13f, t * 0.16f, t * 0.1f }, r3d::alignY(d), L.skin, 0.15f);
        r3d::ball(Vector3Add(b[ha], Vector3Scale(r, (side ? -1.f : 1.f) * t * 0.11f)), t * 0.055f, L.skin);
    }
}

#include "character3d.hpp"

inline CharLook playerCharLook() {
    const auto& c = avatarcfg::player();
    CharLook L; L.character = c.v[avatarcfg::F_CHAR]; L.headgear = c.v[avatarcfg::F_HEADGEAR] != 0;
    L.cape = c.v[avatarcfg::F_CAPE] != 0; L.height = c.v[avatarcfg::F_HEIGHT];
    return L;
}

// ---------------- menuler icin 3D onizleme ----------------
// Avatar her karede kucuk bir dokuya 3D cizilir (ana cizimden once), menulerde resim gibi yerlestirilir.
class AvatarPreview {
public:
    static AvatarPreview& get() { static AvatarPreview p; return p; }
    static constexpr int W = 480, H = 640;

    // norm: 0-1 aynali iskelet (gecersizse bekleme durusu). yaw: editorde dondurme
    void render(const Skeleton& norm, float time, float yaw = 0.f) {
        if (rt_.id == 0) { rt_ = LoadRenderTexture(W, H); SetTextureFilter(rt_.texture, TEXTURE_FILTER_BILINEAR); }
        Vector3 right = { -std::cos(yaw), 0, std::sin(yaw) }, fwd = { -std::sin(yaw), 0, -std::cos(yaw) };
        Body3 b = norm.valid ? toWorld(norm, { 0, 0, 0 }, right, fwd, 0.42f) : idleBody3({ 0, 0, 0 }, right, fwd, time, 0.42f);
        Vector3 eye = { 0, 0.95f, -4.2f };
        Camera3D cam{ eye, { 0, 0.82f, 0 }, { 0, 1, 0 }, 27.f, CAMERA_PERSPECTIVE };
        BeginTextureMode(rt_);
        ClearBackground(BLANK);
        auto& L = r3d::light();
        r3d::Lighting keep = L;
        L.eye = eye; L.sun = Vector3Normalize({ 0.4f, 1.f, -0.9f }); L.fill = Vector3Normalize({ -0.7f, 0.4f, -0.6f });
        L.ambient = 0.55f; L.sunK = 0.55f; L.fillK = 0.25f; L.specK = 0.45f; L.shininess = 22.f; L.fogColor = { 0, 0, 0, 0 }; L.alpha = 1.f;
        float ss = r3d::superSample(); r3d::superSample() = 1.f;
        BeginMode3D(cam); rlDisableBackfaceCulling();
        // oyuncu gorunmuyorsa modelin kendi animasyonu (editorde el sallar)
        if (!drawCharacter3D(norm.valid ? b : Body3{}, playerCharLook(), time, idleAnim_, { 0, 0, 0 }, PI + yaw))
            drawHuman3D(b, avatarcfg::player().look(), time);
        rlEnableBackfaceCulling(); EndMode3D();
        r3d::superSample() = ss;
        L = keep;
        EndTextureMode();
        // kalca ve govde boyunun dokudaki yeri (2D yerlestirme icin)
        Vector2 hip = GetWorldToScreenEx(b[HipCenter], cam, W, H), sh = GetWorldToScreenEx(b[ShoulderCenter], cam, W, H);
        hip_ = hip; torsoPx_ = (std::max)(10.f, std::hypot(sh.x - hip.x, sh.y - hip.y));
        ready_ = true;
    }
    bool ready() const { return ready_; }
    void setIdleAnim(const char* a) { idleAnim_ = a; }
    const Texture2D& texture() const { return rt_.texture; }
    // 2D iskeletin kalcasina ve govde boyuna gore yerlestir
    void draw(const Skeleton& s, float alpha) const {
        if (!ready_) return;
        float k = (std::max)(s.torso(), 8.f) / torsoPx_;
        Vector2 hip = { s[HipCenter].x, s[HipCenter].y };
        DrawTexturePro(rt_.texture, { 0, 0, static_cast<float>(W), -static_cast<float>(H) },
                       { hip.x - hip_.x * k, hip.y - hip_.y * k, W * k, H * k }, { 0, 0 }, 0, ColorAlpha(WHITE, alpha));
    }
    // Dikdortgene sigdir (editor)
    void drawFit(Rectangle r) const {
        if (!ready_) return;
        float k = (std::min)(r.width / W, r.height / H);
        DrawTexturePro(rt_.texture, { 0, 0, static_cast<float>(W), -static_cast<float>(H) },
                       { r.x + (r.width - W * k) / 2, r.y + (r.height - H * k) / 2, W * k, H * k }, { 0, 0 }, 0, WHITE);
    }
private:
    RenderTexture2D rt_{};
    const char* idleAnim_ = "Idle_A";
    Vector2 hip_{ W / 2.f, H * 0.6f };
    float torsoPx_ = 100.f;
    bool ready_ = false;
};
inline void drawHuman2D(const Skeleton& s, float alpha) { AvatarPreview::get().draw(s, alpha); }
inline void drawPlayerHuman3D(const Body3& b) {
    if (!drawCharacter3D(b, playerCharLook(), static_cast<float>(GetTime())))
        drawHuman3D(b, avatarcfg::player().look(), static_cast<float>(GetTime()));
}

// Oyuncunun cizilen elinin yeri ve on kol yonu: insan avatarinda karakter modelinin eli,
// maskotlarda iskeletin eli. Raket ve bowling topu buna baglanir.
inline void avatarHand(const Body3& b, int id, Joint handJ, Vector3& pos, Vector3& fore, const CharLook* look = nullptr) {
    const Joint elbowJ = handJ == HandLeft ? ElbowLeft : ElbowRight;
    pos = b[handJ];
    Vector3 f = Vector3Subtract(b[handJ], b[elbowJ]);
    fore = Vector3Length(f) < 1e-4f ? Vector3{ 0, -1, 0 } : Vector3Normalize(f);
    if (look) { characterHand(b, *look, handJ, pos, fore); return; }
    if (id == AVATAR_HUMAN) characterHand(b, playerCharLook(), handJ, pos, fore);
}
