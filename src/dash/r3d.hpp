// Kinext - kucuk 3D cizim katmani
// Isiklandirma islemcide, kose basina hesaplanir (ortam + iki yonlu isik + parlama + sis).
// Shader gerektirmez: her ekran kartinda ve yazilimsal cizicide ayni gorunur.
#pragma once
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <functional>
#include <vector>

namespace r3d {

struct Mesh3 {
    std::vector<Vector3> pos, nrm;
    std::vector<float> shade;    // kose basina renk carpani (cizgili lobut gibi desenler icin 0-1, -1: ikinci renk)
    std::vector<Color> col;      // istege bagli kose rengi (hazir modeller icin); bos ise cizim rengi kullanilir
};

// --- Sahne isigi ---
struct Lighting {
    Vector3 sun = Vector3Normalize({ -0.4f, 1.f, -0.5f });
    Vector3 fill = Vector3Normalize({ 0.6f, 0.4f, 0.7f });
    Color sunColor = { 255, 246, 230, 255 };
    float ambient = 0.42f, sunK = 0.62f, fillK = 0.22f, specK = 0.35f, shininess = 24.f;
    Vector3 eye{};
    Color fogColor = { 0, 0, 0, 0 };
    float fogStart = 30.f, fogEnd = 80.f;
    float alpha = 1.f;   // tum cizimlere saydamlik (yari saydam karakter icin)
};
inline Lighting& light() { static Lighting L; return L; }

// --- Birim sekiller (bir kez olusturulur) ---
inline Mesh3 makeSphere(int seg = 18, int rings = 12) {
    Mesh3 m;
    auto P = [&](int i, int j) {
        float th = PI * j / rings, ph = 2 * PI * i / seg;
        return Vector3{ std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph) };
    };
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < seg; ++i) {
            Vector3 a = P(i, j), b = P(i + 1, j), c = P(i + 1, j + 1), d = P(i, j + 1);
            for (Vector3 v : { a, c, b, a, d, c }) { m.pos.push_back(v); m.nrm.push_back(v); m.shade.push_back(1); }
        }
    return m;
}
// Y ekseni boyunca 0..1, yaricap 1 (kapakli)
inline Mesh3 makeCylinder(int seg = 24) {
    Mesh3 m;
    for (int i = 0; i < seg; ++i) {
        float a0 = 2 * PI * i / seg, a1 = 2 * PI * (i + 1) / seg;
        Vector3 n0 = { std::cos(a0), 0, std::sin(a0) }, n1 = { std::cos(a1), 0, std::sin(a1) };
        Vector3 b0 = n0, b1 = n1, t0 = { n0.x, 1, n0.z }, t1 = { n1.x, 1, n1.z };
        Vector3 vs[] = { b0, t1, b1, b0, t0, t1 }; Vector3 ns[] = { n0, n1, n1, n0, n0, n1 };
        for (int k = 0; k < 6; ++k) { m.pos.push_back(vs[k]); m.nrm.push_back(ns[k]); m.shade.push_back(1); }
        Vector3 up = { 0, 1, 0 }, dn = { 0, -1, 0 };
        for (Vector3 v : { Vector3{ 0, 1, 0 }, t0, t1 }) { m.pos.push_back(v); m.nrm.push_back(up); m.shade.push_back(1); }
        for (Vector3 v : { Vector3{ 0, 0, 0 }, b1, b0 }) { m.pos.push_back(v); m.nrm.push_back(dn); m.shade.push_back(1); }
    }
    return m;
}
// Merkezde, kenar 1
inline Mesh3 makeBox() {
    Mesh3 m;
    const Vector3 n[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
    for (const auto& f : n) {
        Vector3 u = std::fabs(f.y) > 0.5f ? Vector3{ 1, 0, 0 } : Vector3{ 0, 1, 0 };
        Vector3 v = Vector3CrossProduct(f, u);
        auto c = [&](float a, float b) { return Vector3Add(Vector3Scale(f, 0.5f), Vector3Add(Vector3Scale(u, a * 0.5f), Vector3Scale(v, b * 0.5f))); };
        Vector3 q[] = { c(-1, -1), c(1, -1), c(1, 1), c(-1, 1) };
        for (int k : { 0, 1, 2, 0, 2, 3 }) { m.pos.push_back(q[k]); m.nrm.push_back(f); m.shade.push_back(1); }
    }
    return m;
}
// Donel cisim: profil (yaricap, yukseklik) noktalarindan; band(y) ikinci renk bolgelerini isaretler
inline Mesh3 makeLathe(const std::vector<Vector2>& prof, int seg, const std::function<bool(float)>& band = nullptr) {
    Mesh3 m;
    for (size_t j = 0; j + 1 < prof.size(); ++j) {
        Vector2 p0 = prof[j], p1 = prof[j + 1];
        float dr = p1.x - p0.x, dy = p1.y - p0.y;
        float len = std::sqrt(dr * dr + dy * dy); if (len < 1e-6f) continue;
        float nr = dy / len, ny = -dr / len;   // profil normali (disari)
        float s = band && band((p0.y + p1.y) * 0.5f) ? -1.f : 1.f;
        for (int i = 0; i < seg; ++i) {
            float a0 = 2 * PI * i / seg, a1 = 2 * PI * (i + 1) / seg;
            auto V = [&](Vector2 p, float a) { return Vector3{ p.x * std::cos(a), p.y, p.x * std::sin(a) }; };
            auto N = [&](float a) { return Vector3Normalize({ nr * std::cos(a), ny, nr * std::sin(a) }); };
            Vector3 vs[] = { V(p0, a0), V(p1, a1), V(p0, a1), V(p0, a0), V(p1, a0), V(p1, a1) };
            Vector3 ns[] = { N(a0), N(a1), N(a1), N(a0), N(a0), N(a1) };
            for (int k = 0; k < 6; ++k) { m.pos.push_back(vs[k]); m.nrm.push_back(ns[k]); m.shade.push_back(s); }
        }
    }
    return m;
}

inline const Mesh3& sphere()   { static Mesh3 m = makeSphere(28, 18); return m; }
inline const Mesh3& sphereLo() { static Mesh3 m = makeSphere(14, 9); return m; }
inline const Mesh3& cylinder() { static Mesh3 m = makeCylinder(); return m; }
inline const Mesh3& box()      { static Mesh3 m = makeBox();      return m; }

// --- Grafik stili (tum oyunlar icin ortak; Ayarlar'dan secilir) ---
struct Style {
    int id = 0;                  // 0 klasik, 1 parlak spor, 2 cizgi film, 3 pastel
    Color sky = { 255, 255, 255, 255 }, groundAmb = { 255, 255, 255, 255 };   // yarikure ortam isigi
    float hemi = 0.f;            // 0: tek renk ortam, 1: tam gok/yer renkleri
    float rimK = 0.f; Color rim = { 255, 255, 255, 255 };
    int toonBands = 0;           // >0: basamakli (cizgi film) golgelendirme
    float outline = 0.f;         // dis cizgi kalinligi (metre), 0: yok
    Color outlineCol = { 25, 20, 35, 255 };
    float saturation = 1.f, contrast = 1.f, brightness = 1.f;
    float vignette = 0.f;        // ekran kenari karartma
    Color tint = { 255, 255, 255, 255 };   // genel renk tonu
};
inline Style& style() { static Style S; return S; }
inline const char* styleName(int id, bool en) {
    static const char* tr[] = { "Klasik", "Parlak Spor", "Çizgi Film", "Pastel" };
    static const char* eng[] = { "Classic", "Bright Sports", "Cartoon", "Pastel" };
    id = id < 0 || id > 3 ? 0 : id;
    return en ? eng[id] : tr[id];
}
inline int& styleStamp();
inline void setStyle(int id) {
    ++styleStamp();
    Style S; S.id = id;
    switch (id) {
    case 1:   // Kinect Sports gibi: sicak gunes, gok mavisi ortam, beyaz kenar parlamasi, canli renkler
        S.sky = { 228, 238, 255, 255 }; S.groundAmb = { 255, 228, 195, 255 }; S.hemi = 0.6f;
        S.rimK = 0.42f; S.rim = { 255, 250, 235, 255 };
        S.saturation = 1.35f; S.contrast = 1.15f; S.brightness = 1.0f; S.vignette = 0.32f;
        break;
    case 2:   // cizgi film: 3 basamakli isik, siyah dis cizgiler, doygun renkler
        S.sky = { 235, 240, 255, 255 }; S.groundAmb = { 255, 235, 210, 255 }; S.hemi = 0.3f;
        S.toonBands = 3; S.outline = 0.024f; S.rimK = 0.15f;
        S.saturation = 1.3f; S.contrast = 1.05f; S.brightness = 1.05f; S.vignette = 0.12f;
        break;
    case 3:   // pastel: yumusak isik, dusuk kontrast, acik tonlar
        S.sky = { 230, 225, 255, 255 }; S.groundAmb = { 255, 225, 235, 255 }; S.hemi = 1.f;
        S.rimK = 0.6f; S.rim = { 255, 240, 255, 255 };
        S.saturation = 0.8f; S.contrast = 0.85f; S.brightness = 1.12f; S.tint = { 255, 246, 252, 255 };
        break;
    default: break;
    }
    style() = S;
}

// --- Isik hesabi ---
inline Color shadeColor(Color base, Vector3 p, Vector3 n, float spec) {
    const Lighting& L = light();
    const Style& S = style();
    float d1 = (std::max)(0.f, Vector3DotProduct(n, L.sun));
    float d2 = (std::max)(0.f, Vector3DotProduct(n, L.fill));
    if (S.toonBands > 0) {   // basamakli isik
        d1 = d1 > 0.55f ? 1.f : d1 > 0.12f ? 0.55f : 0.f;
        d2 = d2 > 0.4f ? 0.6f : 0.f;
    }
    float ka = L.ambient, kd = L.sunK * d1 + L.fillK * d2;
    // ortam isigi: yukari bakan yuzeyler gok, asagi bakanlar yer rengini alir
    float up = n.y * 0.5f + 0.5f;
    float ar = 1.f + S.hemi * ((S.groundAmb.r + (S.sky.r - S.groundAmb.r) * up) / 255.f - 1.f);
    float ag = 1.f + S.hemi * ((S.groundAmb.g + (S.sky.g - S.groundAmb.g) * up) / 255.f - 1.f);
    float ab = 1.f + S.hemi * ((S.groundAmb.b + (S.sky.b - S.groundAmb.b) * up) / 255.f - 1.f);
    float r = base.r / 255.f * (ka * ar + kd * L.sunColor.r / 255.f);
    float g = base.g / 255.f * (ka * ag + kd * L.sunColor.g / 255.f);
    float b = base.b / 255.f * (ka * ab + kd * L.sunColor.b / 255.f);
    Vector3 v = Vector3Normalize(Vector3Subtract(L.eye, p));
    if (spec > 0) {
        Vector3 h = Vector3Normalize(Vector3Add(v, L.sun));
        float sp = std::pow((std::max)(0.f, Vector3DotProduct(n, h)), L.shininess) * spec * L.specK;
        if (S.toonBands > 0) sp = sp > 0.25f ? 0.5f * spec : 0.f;
        r += sp; g += sp; b += sp;
    }
    // hafif pozlama: koyu dokular (KayKit, masa, mobilya) simsiyah gorunmesin
    // (pow yerine ucuz egri: koyu tonlari kaldirir, acik tonlari pek degistirmez)
    auto lift = [](float x) { x = (std::max)(x, 0.f); return x < 1.f ? x * (1.28f - 0.22f * x) : x * 1.06f; };
    r = lift(r); g = lift(g); b = lift(b);
    if (S.rimK > 0) {   // kenar parlamasi: karakterleri arka plandan ayirir
        float f = 1.f - (std::max)(0.f, Vector3DotProduct(n, v));
        float rim = f * f * f * S.rimK;
        if (S.toonBands > 0) rim = rim > 0.08f ? S.rimK * 0.6f : 0.f;
        r += rim * S.rim.r / 255.f; g += rim * S.rim.g / 255.f; b += rim * S.rim.b / 255.f;
    }
    // renk ayari: doygunluk, kontrast, parlaklik, ton
    float lum = 0.299f * r + 0.587f * g + 0.114f * b;
    r = lum + (r - lum) * S.saturation; g = lum + (g - lum) * S.saturation; b = lum + (b - lum) * S.saturation;
    r = (r - 0.5f) * S.contrast + 0.5f; g = (g - 0.5f) * S.contrast + 0.5f; b = (b - 0.5f) * S.contrast + 0.5f;
    r *= S.brightness * S.tint.r / 255.f; g *= S.brightness * S.tint.g / 255.f; b *= S.brightness * S.tint.b / 255.f;
    if (L.fogColor.a > 0) {
        float dist = Vector3Distance(L.eye, p);
        float f = std::clamp((dist - L.fogStart) / (L.fogEnd - L.fogStart), 0.f, 1.f) * L.fogColor.a / 255.f;
        r = r * (1 - f) + L.fogColor.r / 255.f * f;
        g = g * (1 - f) + L.fogColor.g / 255.f * f;
        b = b * (1 - f) + L.fogColor.b / 255.f * f;
    }
    auto c8 = [](float x) { return static_cast<unsigned char>(std::clamp(x, 0.f, 1.f) * 255.f); };
    return { c8(r), c8(g), c8(b), static_cast<unsigned char>(base.a * L.alpha) };
}

inline bool& outlineSuspended() { static bool b = false; return b; }

// Mesh'i donusumle ciz. col2: desen bolgelerinin rengi (lobut seridi gibi)
inline void draw(const Mesh3& m, const Matrix& M, Color col, float spec = 0.f, Color col2 = BLANK) {
    Matrix N = MatrixTranspose(MatrixInvert(M));
    const size_t n = m.pos.size();
    if (n == 0) return;
    const Lighting& L = light();
    const Style& S = style();
    const bool outline = S.outline > 0 && !outlineSuspended() && col.a == 255 && L.alpha >= 1.f;
    static std::vector<Vector3> P, Q;
    P.resize(n); Q.resize(n);
    for (size_t i = 0; i < n; ++i) {
        P[i] = Vector3Transform(m.pos[i], M);
        Vector3 q = { m.nrm[i].x * N.m0 + m.nrm[i].y * N.m4 + m.nrm[i].z * N.m8,
                      m.nrm[i].x * N.m1 + m.nrm[i].y * N.m5 + m.nrm[i].z * N.m9,
                      m.nrm[i].x * N.m2 + m.nrm[i].y * N.m6 + m.nrm[i].z * N.m10 };
        Q[i] = Vector3Normalize(q);
    }
    rlBegin(RL_TRIANGLES);
    for (size_t i = 0; i < n; ++i) {
        if (i % 3 == 0) rlCheckRenderBatchLimit(3);
        Color base = !m.col.empty() ? Color{ static_cast<unsigned char>(m.col[i].r * col.r / 255), static_cast<unsigned char>(m.col[i].g * col.g / 255),
                                             static_cast<unsigned char>(m.col[i].b * col.b / 255), col.a }
                   : (m.shade[i] < 0 && col2.a > 0) ? col2 : col;
        Color c = shadeColor(base, P[i], Q[i], spec);
        rlColor4ub(c.r, c.g, c.b, c.a);
        rlVertex3f(P[i].x, P[i].y, P[i].z);
    }
    rlEnd();
    if (!outline) return;
    // dis cizgi ("ters kabuk"): normaller boyunca sisirilmis sekil, sadece kameraya arkasi donuk ucgenler
    const float w = S.outline * (std::max)(1.f, Vector3Distance(L.eye, P[0]) / 6.f);   // uzakta da gorunsun
    rlBegin(RL_TRIANGLES);
    for (size_t i = 0; i + 2 < n; i += 3) {
        Vector3 nc = Vector3Add(Vector3Add(Q[i], Q[i + 1]), Q[i + 2]);
        Vector3 pc = Vector3Scale(Vector3Add(Vector3Add(P[i], P[i + 1]), P[i + 2]), 1.f / 3.f);
        if (Vector3DotProduct(nc, Vector3Subtract(L.eye, pc)) > 0) continue;   // on yuz: cizme
        rlCheckRenderBatchLimit(3);
        rlColor4ub(S.outlineCol.r, S.outlineCol.g, S.outlineCol.b, 255);
        for (int k = 0; k < 3; ++k) {
            Vector3 v = Vector3Add(P[i + k], Vector3Scale(Q[i + k], w));
            rlVertex3f(v.x, v.y, v.z);
        }
    }
    rlEnd();
}

// Hazir model (.km3): "KM3\0", kose sayisi, renk var mi; her kose: konum, normal, golge (+ RGBA)
inline Mesh3 loadKM3(const char* path) {
    Mesh3 m;
    FILE* f = std::fopen(path, "rb");
    if (!f) return m;
    char magic[4]{};
    unsigned n = 0, hasCol = 0;
    if (std::fread(magic, 1, 4, f) == 4 && std::memcmp(magic, "KM3", 4) == 0 && std::fread(&n, 4, 1, f) == 1 && std::fread(&hasCol, 4, 1, f) == 1 && n < 2000000) {
        m.pos.resize(n); m.nrm.resize(n); m.shade.resize(n);
        if (hasCol) m.col.resize(n);
        for (unsigned i = 0; i < n; ++i) {
            float v[7];
            if (std::fread(v, 4, 7, f) != 7) { m = Mesh3{}; break; }
            m.pos[i] = { v[0], v[1], v[2] }; m.nrm[i] = { v[3], v[4], v[5] }; m.shade[i] = v[6];
            if (hasCol && std::fread(&m.col[i], 4, 1, f) != 1) { m = Mesh3{}; break; }
        }
    }
    std::fclose(f);
    if (m.pos.size() % 3) m = Mesh3{};
    return m;
}
// assets/models3d/<ad>.km3 bir kez yuklenir; bulunamazsa bos model (cizim atlanir)
inline const Mesh3& model(const std::string& name) {
    static std::map<std::string, Mesh3> cache;
    auto it = cache.find(name);
    if (it == cache.end()) {
        it = cache.emplace(name, loadKM3(("assets/models3d/" + name + ".km3").c_str())).first;
        TraceLog(LOG_INFO, "KINEXT: model %s %s", name.c_str(), it->second.pos.empty() ? "BULUNAMADI" : "yuklendi");
    }
    return it->second;
}
inline bool hasModel(const std::string& name) { return !model(name).pos.empty(); }

// --- Onbellekli cizim (performans) ---
// Isik hesabi kose basina pahali; kipirdamayan nesnelerde (mobilya, masa, yan pist lobutlari) bir kez
// hesaplanip saklanir, hareketli kalabalikta da renkler bir kez hesaplanip sadece konumlar donusturulur.
inline std::vector<Color> bakeColors(const Mesh3& m, const Matrix& M, Color col, float spec = 0.f, Color col2 = BLANK) {
    Matrix N = MatrixTranspose(MatrixInvert(M));
    std::vector<Color> out(m.pos.size());
    for (size_t i = 0; i < m.pos.size(); ++i) {
        Vector3 P = Vector3Transform(m.pos[i], M);
        Vector3 q = Vector3Normalize({ m.nrm[i].x * N.m0 + m.nrm[i].y * N.m4 + m.nrm[i].z * N.m8,
                                       m.nrm[i].x * N.m1 + m.nrm[i].y * N.m5 + m.nrm[i].z * N.m9,
                                       m.nrm[i].x * N.m2 + m.nrm[i].y * N.m6 + m.nrm[i].z * N.m10 });
        Color base = !m.col.empty() ? Color{ static_cast<unsigned char>(m.col[i].r * col.r / 255), static_cast<unsigned char>(m.col[i].g * col.g / 255),
                                             static_cast<unsigned char>(m.col[i].b * col.b / 255), col.a }
                   : (m.shade[i] < 0 && col2.a > 0) ? col2 : col;
        out[i] = shadeColor(base, P, q, spec);
    }
    return out;
}
// Renkleri onceden hesaplanmis modeli M ile ciz (isik yeniden hesaplanmaz)
inline void drawPrelit(const Mesh3& m, const Matrix& M, const std::vector<Color>& C) {
    const size_t n = (std::min)(m.pos.size(), C.size());
    rlBegin(RL_TRIANGLES);
    for (size_t i = 0; i < n; ++i) {
        if (i % 3 == 0) rlCheckRenderBatchLimit(3);
        const Vector3& v = m.pos[i];
        rlColor4ub(C[i].r, C[i].g, C[i].b, C[i].a);
        rlVertex3f(M.m0 * v.x + M.m4 * v.y + M.m8 * v.z + M.m12, M.m1 * v.x + M.m5 * v.y + M.m9 * v.z + M.m13, M.m2 * v.x + M.m6 * v.y + M.m10 * v.z + M.m14);
    }
    rlEnd();
}
// Duragan nesne: matris, renk ya da kamera belirgin degisirse yeniden hesaplanir
struct Baked { Matrix M{}; Vector3 eye{}; Color col{}; const Mesh3* mesh = nullptr; std::vector<Color> C; int styleId = -1; };
inline int& styleStamp() { static int s = 0; return s; }
inline void drawStatic(const Mesh3& m, const Matrix& M, Color col, float spec, Baked& b, Color col2 = BLANK) {
    if (m.pos.empty()) return;
    const Lighting& L = light();
    bool same = b.mesh == &m && std::memcmp(&b.M, &M, sizeof(Matrix)) == 0 && std::memcmp(&b.col, &col, sizeof(Color)) == 0
                && Vector3Distance(b.eye, L.eye) < 0.4f && b.styleId == styleStamp() && b.C.size() == m.pos.size();
    if (!same) { b.C = bakeColors(m, M, col, spec, col2); b.M = M; b.eye = L.eye; b.col = col; b.mesh = &m; b.styleId = styleStamp(); }
    drawPrelit(m, M, b.C);
}

// 3D sahne basi/sonu: kendi sekillerimiz iki yuzlu cizilir (yuz yonune bagli kesilme olmasin)
inline void beginScene(const Camera3D& cam) { BeginMode3D(cam); rlDisableBackfaceCulling(); }
// Kenar yumusatma icin sahne 2 kat cozunurlukte cizilir; 2D cizimler bu olcekle buyutulur
inline float& superSample() { static float s = 1.f; return s; }

// Bolunmus ekran: sahneyi sanal ekranin bir dikdortgenine (1280x720 koordinatlarinda) cizer.
// Kendi izdusumunu kurar (en-boy orani dikdortgene gore), sonra tam ekrana geri doner.
inline void beginSceneViewport(const Camera3D& cam, float x, float y, float w, float h) {
    rlDrawRenderBatchActive();
    const float ss = superSample();
    rlViewport(static_cast<int>(x * ss), static_cast<int>((720.f - y - h) * ss), static_cast<int>(w * ss), static_cast<int>(h * ss));
    rlMatrixMode(RL_PROJECTION);
    rlPushMatrix();
    rlLoadIdentity();
    const double top = RL_CULL_DISTANCE_NEAR * std::tan(cam.fovy * 0.5 * DEG2RAD), right = top * (w / h);
    rlFrustum(-right, right, -top, top, RL_CULL_DISTANCE_NEAR, RL_CULL_DISTANCE_FAR);
    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();
    Matrix view = MatrixLookAt(cam.position, cam.target, cam.up);
    rlMultMatrixf(MatrixToFloat(view));
    rlEnableDepthTest();
    rlDisableBackfaceCulling();
}
inline void endSceneViewport() {
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    rlMatrixMode(RL_PROJECTION);
    rlPopMatrix();
    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();
    const float ss = superSample();
    rlViewport(0, 0, static_cast<int>(1280 * ss), static_cast<int>(720 * ss));
    rlDisableDepthTest();
    if (ss != 1.f) rlScalef(ss, ss, 1.f);
}

inline void endScene() {
    rlEnableBackfaceCulling(); EndMode3D();
    if (superSample() != 1.f) rlScalef(superSample(), superSample(), 1.f);   // EndMode3D 2D olcegini sifirlar
    // stile gore ekran kenarlarini karart (sinematik his)
    float v = style().vignette;
    if (v > 0) {
        const int W = 1280, H = 720, e = 260;
        Color dark = { 0, 0, 0, static_cast<unsigned char>(255 * v) }, clear = { 0, 0, 0, 0 };
        DrawRectangleGradientV(0, 0, W, e / 2, dark, clear);
        DrawRectangleGradientV(0, H - e / 2, W, e / 2, clear, dark);
        DrawRectangleGradientH(0, 0, e, H, dark, clear);
        DrawRectangleGradientH(W - e, 0, e, H, clear, dark);
    }
}

// --- Kolay cizim yardimcilari ---
inline Matrix trs(Vector3 t, Vector3 s, Matrix rot = MatrixIdentity()) {
    return MatrixMultiply(MatrixMultiply(MatrixScale(s.x, s.y, s.z), rot), MatrixTranslate(t.x, t.y, t.z));
}
// Y eksenini d yonune ceviren donus
inline Matrix alignY(Vector3 d) {
    Vector3 y = { 0, 1, 0 };
    d = Vector3Normalize(d);
    float c = Vector3DotProduct(y, d);
    if (c > 0.9999f) return MatrixIdentity();
    if (c < -0.9999f) return MatrixRotateX(PI);
    Vector3 ax = Vector3Normalize(Vector3CrossProduct(y, d));
    return MatrixRotate(ax, std::acos(c));
}

inline void ball(Vector3 c, float r, Color col, float spec = 0.f) { draw(sphere(), trs(c, { r, r, r }), col, spec); }
inline void ballLo(Vector3 c, float r, Color col) { draw(sphereLo(), trs(c, { r, r, r }), col); }
inline void ellipsoid(Vector3 c, Vector3 r, Color col, Matrix rot = MatrixIdentity(), float spec = 0.f) { draw(sphere(), trs(c, r, rot), col, spec); }
inline void ellipsoid(Vector3 c, Vector3 r, Matrix rot, Color col, float spec = 0.f) { draw(sphere(), trs(c, r, rot), col, spec); }
inline void cube(Vector3 c, Vector3 size, Color col, float yaw = 0.f, float spec = 0.f) { draw(box(), trs(c, size, MatrixRotateY(yaw)), col, spec); }
inline void cubeRot(Vector3 c, Vector3 size, Matrix rot, Color col, float spec = 0.f) { draw(box(), trs(c, size, rot), col, spec); }
// a'dan b'ye tek parca, puruzsuz uzuv: iki ucu yarim kure, araya incelen govde (ra -> rb)
inline void limb(Vector3 a, Vector3 b, float ra, float rb, Color col, float spec = 0.f) {
    Vector3 d = Vector3Subtract(b, a);
    float len = Vector3Length(d);
    if (len < 1e-5f) { ball(a, (std::max)(ra, rb), col, spec); return; }
    Vector3 ax = Vector3Scale(d, 1.f / len);
    Vector3 t1 = std::fabs(ax.y) < 0.9f ? Vector3Normalize(Vector3CrossProduct(ax, { 0, 1, 0 })) : Vector3Normalize(Vector3CrossProduct(ax, { 1, 0, 0 }));
    Vector3 t2 = Vector3CrossProduct(ax, t1);
    const int seg = 24, cap = 7;
    // enlem halkalari: a ucunun yarim kuresi (-90..0), b ucunun yarim kuresi (0..90)
    std::vector<std::pair<Vector3, float>> rings;   // (merkez, yaricap) + enlem acisi
    std::vector<float> lat;
    for (int i = 0; i <= cap; ++i) { float th = -PI / 2 + PI / 2 * i / cap; rings.push_back({ Vector3Add(a, Vector3Scale(ax, std::sin(th) * ra)), std::cos(th) * ra }); lat.push_back(th); }
    for (int i = 0; i <= cap; ++i) { float th = PI / 2 * i / cap; rings.push_back({ Vector3Add(b, Vector3Scale(ax, std::sin(th) * rb)), std::cos(th) * rb }); lat.push_back(th); }
    static Mesh3 m;
    m.pos.clear(); m.nrm.clear(); m.shade.clear();
    auto V = [&](size_t ri, int k, Vector3& p, Vector3& n) {
        float ph = 2 * PI * k / seg;
        Vector3 radial = Vector3Add(Vector3Scale(t1, std::cos(ph)), Vector3Scale(t2, std::sin(ph)));
        p = Vector3Add(rings[ri].first, Vector3Scale(radial, rings[ri].second));
        n = Vector3Normalize(Vector3Add(Vector3Scale(radial, std::cos(lat[ri])), Vector3Scale(ax, std::sin(lat[ri]))));
    };
    for (size_t ri = 0; ri + 1 < rings.size(); ++ri)
        for (int k = 0; k < seg; ++k) {
            Vector3 p[4], n[4];
            V(ri, k, p[0], n[0]); V(ri, k + 1, p[1], n[1]); V(ri + 1, k + 1, p[2], n[2]); V(ri + 1, k, p[3], n[3]);
            for (int q : { 0, 1, 2, 0, 2, 3 }) { m.pos.push_back(p[q]); m.nrm.push_back(n[q]); m.shade.push_back(1); }
        }
    draw(m, MatrixIdentity(), col, spec);
}
inline void capsule(Vector3 a, Vector3 b, float r, Color col, float spec = 0.f) { limb(a, b, r, r, col, spec); }
inline void rod(Vector3 a, Vector3 b, float r, Color col, float spec = 0.f) {
    Vector3 d = Vector3Subtract(b, a);
    float len = Vector3Length(d);
    if (len > 1e-4f) draw(cylinder(), trs(a, { r, len, r }, alignY(d)), col, spec);
}

// Yere dusen yumusak golge (sahnenin opak kisimlarindan sonra cizilmeli)
inline void shadow(Vector3 p, float r, float alpha = 0.35f, float groundY = 0.f) {
    const int seg = 20;
    rlCheckRenderBatchLimit(seg * 3 * 2);
    rlBegin(RL_TRIANGLES);
    for (int ring = 0; ring < 2; ++ring) {
        float rr = ring ? r : r * 0.6f, a = ring ? alpha * 0.5f : alpha;
        for (int i = 0; i < seg; ++i) {
            float a0 = 2 * PI * i / seg, a1 = 2 * PI * (i + 1) / seg;
            rlColor4f(0, 0, 0, a);
            rlVertex3f(p.x, groundY + 0.004f + ring * 0.001f, p.z);
            rlVertex3f(p.x + std::cos(a1) * rr, groundY + 0.004f + ring * 0.001f, p.z + std::sin(a1) * rr);
            rlVertex3f(p.x + std::cos(a0) * rr, groundY + 0.004f + ring * 0.001f, p.z + std::sin(a0) * rr);
        }
    }
    rlEnd();
}

// Duz renkli (isiksiz) dortgen: zemin cizgileri, isaretler
inline void flatQuad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color col) {
    rlCheckRenderBatchLimit(6);
    rlBegin(RL_TRIANGLES);
    rlColor4ub(col.r, col.g, col.b, col.a);
    for (Vector3 v : { a, b, c, a, c, d }) rlVertex3f(v.x, v.y, v.z);
    for (Vector3 v : { a, c, b, a, d, c }) rlVertex3f(v.x, v.y, v.z);
    rlEnd();
}
// Isikli yatay zemin parcasi (yukari bakan)
inline void ground(float x0, float z0, float x1, float z1, float y, Color col, float spec = 0.f) {
    Vector3 c = { (x0 + x1) / 2, y - 0.005f, (z0 + z1) / 2 };
    outlineSuspended() = true;   // zemine dis cizgi yok
    draw(box(), trs(c, { x1 - x0, 0.01f, z1 - z0 }), col, spec);
    outlineSuspended() = false;
}

// Dokulu dortgen (karakter parcalari icin): 4 kose, saat yonunde ust-sol'dan
inline void texQuad(Texture2D tex, Vector3 tl, Vector3 tr, Vector3 br, Vector3 bl, Color tint, bool flipX = false) {
    rlCheckRenderBatchLimit(8);
    rlSetTexture(tex.id);
    rlBegin(RL_QUADS);
    rlColor4ub(tint.r, tint.g, tint.b, tint.a);
    float u0 = flipX ? 1.f : 0.f, u1 = flipX ? 0.f : 1.f;
    // iki yuzlu: on ve arka
    rlTexCoord2f(u0, 0); rlVertex3f(tl.x, tl.y, tl.z);
    rlTexCoord2f(u0, 1); rlVertex3f(bl.x, bl.y, bl.z);
    rlTexCoord2f(u1, 1); rlVertex3f(br.x, br.y, br.z);
    rlTexCoord2f(u1, 0); rlVertex3f(tr.x, tr.y, tr.z);
    rlTexCoord2f(u0, 0); rlVertex3f(tl.x, tl.y, tl.z);
    rlTexCoord2f(u1, 0); rlVertex3f(tr.x, tr.y, tr.z);
    rlTexCoord2f(u1, 1); rlVertex3f(br.x, br.y, br.z);
    rlTexCoord2f(u0, 1); rlVertex3f(bl.x, bl.y, bl.z);
    rlEnd();
    rlSetTexture(0);
}

// --- Dokulu hazir modeller (.kt3, Quaternius Nature Kit) ---
// Her parca: doku adi (32 bayt), maske (yaprak: saydam kenarli), kose sayisi, koseler (konum, normal, uv).
// Yaprak gibi maskeli parcalar sahne kurulurken bir kez arkadan one siralanir ve derinlik yazmadan
// harmanlanarak cizilir: golgelendirici (shader) gerektirmez, yazilimsal cizicide de ayni gorunur.
struct TexPrim { Texture2D tex{}; bool mask = false; std::vector<Vector3> pos, nrm; std::vector<Vector2> uv; };
struct TexModel { std::vector<TexPrim> prims; };
inline Texture2D natureTexture(const std::string& file) {
    static std::map<std::string, Texture2D> cache;
    auto it = cache.find(file);
    if (it == cache.end()) {
        Texture2D t = LoadTexture(("assets/models3d/nature/" + file).c_str());
        if (t.id) { GenTextureMipmaps(&t); SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR); }
        it = cache.emplace(file, t).first;
    }
    return it->second;
}
inline const TexModel& texModel(const std::string& name) {
    static std::map<std::string, TexModel> cache;
    auto it = cache.find(name);
    if (it != cache.end()) return it->second;
    TexModel m;
    if (FILE* f = std::fopen(("assets/models3d/nature/" + name + ".kt3").c_str(), "rb")) {
        char magic[4]{}; unsigned np = 0;
        if (std::fread(magic, 1, 4, f) == 4 && std::memcmp(magic, "KT3", 4) == 0 && std::fread(&np, 4, 1, f) == 1 && np < 64) {
            for (unsigned k = 0; k < np; ++k) {
                char tn[33]{}; unsigned mask = 0, n = 0;
                if (std::fread(tn, 1, 32, f) != 32 || std::fread(&mask, 4, 1, f) != 1 || std::fread(&n, 4, 1, f) != 1 || n > 1000000) { m = TexModel{}; break; }
                TexPrim p; p.mask = mask != 0; p.pos.resize(n); p.nrm.resize(n); p.uv.resize(n);
                std::vector<float> v(static_cast<size_t>(n) * 8);
                if (std::fread(v.data(), 4, v.size(), f) != v.size()) { m = TexModel{}; break; }
                for (unsigned i = 0; i < n; ++i) {
                    const float* q = &v[i * 8];
                    p.pos[i] = { q[0], q[1], q[2] }; p.nrm[i] = { q[3], q[4], q[5] }; p.uv[i] = { q[6], q[7] };
                }
                p.tex = natureTexture(tn);
                m.prims.push_back(std::move(p));
            }
        }
        std::fclose(f);
    }
    TraceLog(LOG_INFO, "KINEXT: model %s %s", name.c_str(), m.prims.empty() ? "BULUNAMADI" : "yuklendi");
    return cache.emplace(name, std::move(m)).first->second;
}
inline bool hasTexModel(const std::string& name) { return !texModel(name).prims.empty(); }

// Duragan dokulu sahne (agaclar, cicekler, kayalar): isik bir kez hesaplanir, yapraklar bir kez siralanir.
class Scenery {
public:
    ~Scenery() { if (IsWindowReady()) freeGpu(); }   // pencere kapandiktan sonra GPU kaynagina dokunma
    void clear() { items_.clear(); built_ = false; bi_ = 0; tris_.clear(); freeGpu(); }
    void add(const std::string& name, Vector3 at, float scale, float yaw = 0.f, Color tint = WHITE) {
        items_.push_back({ name, MatrixMultiply(MatrixMultiply(MatrixScale(scale, scale, scale), MatrixRotateY(yaw)), MatrixTranslate(at.x, at.y, at.z)), tint });
        built_ = false;
    }
    bool empty() const { return items_.empty(); }
    // Isik/sis o anki light() ayarlarindan alinir; ref: isik ve siralama icin goz konumu
    // Sahneyi parca parca kurar (her cagrida en fazla `budget` model); oyun bu sirada yukleme cubugu gosterir.
    // Donus: ilerleme 0..1 (1 = hazir). Isik/sis o anki light() ayarlarindan alinir; ref: isik ve siralama icin goz.
    float buildStep(Vector3 ref, int budget = 6) {
        if (built_) return 1.f;
        if (bi_ == 0) { opaque_.clear(); leaves_.clear(); opIdx_.clear(); tris_.clear(); }
        Lighting& L = light(); Vector3 keepEye = L.eye; L.eye = ref;
        for (int n = 0; n < budget && bi_ < items_.size(); ++n, ++bi_) {
            const auto& it = items_[bi_];
            const TexModel& m = texModel(it.name);
            Matrix N = MatrixTranspose(MatrixInvert(it.M));
            for (const auto& p : m.prims) {
                if (!p.tex.id) continue;
                Batch* b = nullptr;
                if (!p.mask) {
                    auto f = opIdx_.find(p.tex.id);
                    if (f == opIdx_.end()) { opIdx_[p.tex.id] = opaque_.size(); opaque_.push_back({ p.tex.id, {} }); b = &opaque_.back(); }
                    else b = &opaque_[f->second];
                }
                for (size_t i = 0; i + 2 < p.pos.size(); i += 3) {
                    Tri t{ 0, p.tex.id, {} };
                    Vector3 c{};
                    for (int k = 0; k < 3; ++k) {
                        Vector3 P = Vector3Transform(p.pos[i + k], it.M);
                        const Vector3& nn = p.nrm[i + k];
                        Vector3 q = Vector3Normalize({ nn.x * N.m0 + nn.y * N.m4 + nn.z * N.m8, nn.x * N.m1 + nn.y * N.m5 + nn.z * N.m9, nn.x * N.m2 + nn.y * N.m6 + nn.z * N.m10 });
                        if (p.mask) {   // yaprak kartlari iki yuzlu: isik kameraya bakan yuze gore
                            if (Vector3DotProduct(q, Vector3Subtract(ref, P)) < 0) q = Vector3Negate(q);
                            q = Vector3Normalize(Vector3Add(q, { 0, 0.6f, 0 }));   // yumusak, yukaridan aydinlanan tac
                        }
                        Color col = shadeColor(it.tint, P, q, 0.f);
                        t.v[k] = { P, p.uv[i + k], col };
                        c = Vector3Add(c, P);
                    }
                    if (p.mask) { t.d = Vector3Distance(ref, Vector3Scale(c, 1.f / 3.f)); tris_.push_back(t); }
                    else for (int k = 0; k < 3; ++k) b->v.push_back(t.v[k]);
                }
            }
        }
        L.eye = keepEye;
        if (bi_ < items_.size()) return 0.9f * static_cast<float>(bi_) / static_cast<float>(items_.size());
        // Once dokuya, sonra uzakliga gore (arkadan one): ayni dokulu yapraklar tek parca olur.
        // (Yalnizca uzakliga gore siralamak her doku degisiminde yeni parca acip binlerce kucuk
        // parca uretiyordu; GPU'ya binlerce ayri mesh yuklenip cizim cok yavasliyordu.)
        std::sort(tris_.begin(), tris_.end(), [](const Tri& a, const Tri& b) { return a.tex != b.tex ? a.tex < b.tex : a.d > b.d; });
        for (const auto& t : tris_) {
            if (leaves_.empty() || leaves_.back().tex != t.tex) leaves_.push_back({ t.tex, {} });
            for (int k = 0; k < 3; ++k) leaves_.back().v.push_back(t.v[k]);
        }
        tris_.clear(); tris_.shrink_to_fit(); opIdx_.clear();
        built_ = true; bi_ = 0;
        uploadGpu();
        return 1.f;
    }
    void build(Vector3 ref) { while (buildStep(ref, 1 << 30) < 1.f) {} }
    bool built() const { return built_; }
    // GPU'ya yuklenmis sabit agaclar: her karede koseleri yeniden gondermez (cok daha hizli).
    // Yukleme olmazsa (or. yazilimsal cizici) eski yontemle cizer.
    void draw() const {
        if (gpuOk_) {
            for (const auto& g : gpuOpaque_) DrawMesh(g.mesh, g.mat, MatrixIdentity());
            rlDrawRenderBatchActive();
            rlDisableDepthMask();
            for (const auto& g : gpuLeaves_) DrawMesh(g.mesh, g.mat, MatrixIdentity());
            rlDrawRenderBatchActive();
            rlEnableDepthMask();
            return;
        }
        for (const auto& b : opaque_) drawBatch(b);
        rlDrawRenderBatchActive();
        rlDisableDepthMask();
        for (const auto& b : leaves_) drawBatch(b);
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
    }
    // Ucgen sayisi (performans olcumu icin)
    size_t triangles() const {
        size_t n = 0;
        for (const auto& b : opaque_) n += b.v.size() / 3;
        for (const auto& b : leaves_) n += b.v.size() / 3;
        return n;
    }
private:
    struct GpuBatch { Mesh mesh{}; Material mat{}; };
    std::vector<GpuBatch> gpuOpaque_, gpuLeaves_;
    bool gpuOk_ = false;
    void freeGpu() {
        for (auto* list : { &gpuOpaque_, &gpuLeaves_ })
            for (auto& g : *list) { UnloadMesh(g.mesh); MemFree(g.mat.maps); }
        gpuOpaque_.clear(); gpuLeaves_.clear(); gpuOk_ = false;
    }
    void uploadGpu() {
        freeGpu();
        if (!IsWindowReady()) return;
        bool ok = true;
        auto make = [&](const std::vector<Batch>& src, std::vector<GpuBatch>& dst) {
            for (const auto& b : src) {
                if (b.v.empty()) continue;
                GpuBatch g;
                Mesh& m = g.mesh;
                m.vertexCount = static_cast<int>(b.v.size());
                m.triangleCount = m.vertexCount / 3;
                m.vertices = static_cast<float*>(MemAlloc(sizeof(float) * 3 * m.vertexCount));
                m.texcoords = static_cast<float*>(MemAlloc(sizeof(float) * 2 * m.vertexCount));
                m.colors = static_cast<unsigned char*>(MemAlloc(4 * m.vertexCount));
                for (int i = 0; i < m.vertexCount; ++i) {
                    const Vtx& v = b.v[i];
                    m.vertices[i * 3] = v.p.x; m.vertices[i * 3 + 1] = v.p.y; m.vertices[i * 3 + 2] = v.p.z;
                    m.texcoords[i * 2] = v.uv.x; m.texcoords[i * 2 + 1] = v.uv.y;
                    m.colors[i * 4] = v.c.r; m.colors[i * 4 + 1] = v.c.g; m.colors[i * 4 + 2] = v.c.b; m.colors[i * 4 + 3] = v.c.a;
                }
                UploadMesh(&m, false);
                if (m.vboId == nullptr || m.vboId[0] == 0) ok = false;
                g.mat = LoadMaterialDefault();
                Texture2D t{}; t.id = b.tex; t.width = t.height = 1; t.mipmaps = 1; t.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
                g.mat.maps[MATERIAL_MAP_DIFFUSE].texture = t;
                dst.push_back(g);
            }
        };
        make(opaque_, gpuOpaque_);
        make(leaves_, gpuLeaves_);
        gpuOk_ = ok && !(gpuOpaque_.empty() && gpuLeaves_.empty());
        if (!gpuOk_) freeGpu();
    }
public:
    struct Item { std::string name; Matrix M; Color tint; };
    struct Vtx { Vector3 p; Vector2 uv; Color c; };
    struct Batch { unsigned tex; std::vector<Vtx> v; };
    struct Tri { float d; unsigned tex; Vtx v[3]; };
    size_t bi_ = 0;
    std::map<unsigned, size_t> opIdx_;
    std::vector<Tri> tris_;
    static void drawBatch(const Batch& b) {
        const size_t CH = 3000;   // bir parti dolunca doku sifirlanmasin diye parcalara bolunur
        for (size_t s = 0; s < b.v.size(); s += CH) {
            const size_t e = (std::min)(b.v.size(), s + CH);
            rlCheckRenderBatchLimit(static_cast<int>(e - s));
            rlSetTexture(b.tex);
            rlBegin(RL_TRIANGLES);
            for (size_t i = s; i < e; ++i) {
                const Vtx& v = b.v[i];
                rlColor4ub(v.c.r, v.c.g, v.c.b, v.c.a);
                rlTexCoord2f(v.uv.x, v.uv.y);
                rlVertex3f(v.p.x, v.p.y, v.p.z);
            }
            rlEnd();
            rlSetTexture(0);
        }
    }
    std::vector<Item> items_;
    std::vector<Batch> opaque_, leaves_;
    bool built_ = false;
};

} // namespace r3d
