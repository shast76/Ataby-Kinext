// Kinext 1.0 Dashboard - tema, yazi tipleri, el imleci ve secim (hover) sistemi
#pragma once
#include "../skeleton.hpp"
#include "lang.hpp"
#include "raylib.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>
#include <vector>

constexpr int VW = 1280, VH = 720;   // sanal cozunurluk: pencere ne olursa olsun buna gore cizilir

// --- Vurgu renkleri (Xbox One'daki gibi kullanici secer) ---
struct AccentColor {
    const char* tr; const char* en; Color color;
    const char* name() const { return T(tr, en); }
};
inline const AccentColor ACCENTS[] = {
    { "Mavi", "Blue",           {   0, 120, 215, 255 } },
    { "Yeşil", "Green",         {  16, 124,  16, 255 } },
    { "Kırmızı", "Red",         { 200,  30,  45, 255 } },
    { "Turuncu", "Orange",      { 225, 105,  20, 255 } },
    { "Pembe", "Pink",          { 225,   0, 135, 255 } },
    { "Mor", "Purple",          { 120,  50, 190, 255 } },
    { "Turkuaz", "Teal",        {   0, 145, 155, 255 } },
    { "Sarı", "Yellow",         { 205, 160,   0, 255 } },
    { "Kahverengi", "Brown",    { 135,  85,  45, 255 } },
    { "Gri", "Gray",            {  95,  98, 110, 255 } },
};
constexpr int ACCENT_COUNT = sizeof(ACCENTS) / sizeof(ACCENTS[0]);

// --- Yazi tipleri: Windows'ta Segoe UI (Xbox One'in yazi tipi), yoksa DejaVu, o da yoksa varsayilan ---
struct Fonts {
    Font light{}, regular{}, bold{};

    void load() {
        // Harfler: Latin + Latin-1 + Latin Extended-A (Turkce, Almanca, Fransizca, Ispanyolca) + Kiril (Rusca)
        std::vector<int> cpv;
        auto range = [&](int a, int z) { for (int c = a; c <= z; ++c) cpv.push_back(c); };
        range(0x20, 0x7E);     // ASCII
        range(0xA0, 0xFF);     // Latin-1: ä ö ü ß é è ç ñ ¿ ¡ « » ...
        range(0x100, 0x17F);   // Latin Extended-A: ğ ı ş İ œ ...
        range(0x400, 0x45F);   // Kiril: А-я, Ё ё
        for (int c : { 0x2022, 0x2026, 0x2192, 0x2190, 0x25CF, 0x25CB, 0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x201E, 0x20AC, 0x2116 }) cpv.push_back(c);
        int* cps = cpv.data();
        int count = static_cast<int>(cpv.size());
        light   = loadFirst({ "C:/Windows/Fonts/segoeuil.ttf", "C:/Windows/Fonts/segoeui.ttf",
                              "/usr/share/fonts/truetype/dejavu/DejaVuSans-ExtraLight.ttf",
                              "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf" }, cps, count);
        regular = loadFirst({ "C:/Windows/Fonts/segoeui.ttf",
                              "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf" }, cps, count);
        bold    = loadFirst({ "C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/segoeui.ttf",
                              "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf" }, cps, count);
    }

private:
    static Font loadFirst(std::initializer_list<const char*> paths, int* cps, int count) {
        for (const char* p : paths) {
            if (!FileExists(p)) continue;
            Font f = LoadFontEx(p, 72, cps, count);
            if (f.texture.id != 0) { SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR); return f; }
        }
        return GetFontDefault();
    }
};

inline void text(const Font& f, const std::string& s, float x, float y, float size, Color c) {
    DrawTextEx(f, s.c_str(), { x, y }, size, 0, c);
}
inline float textWidth(const Font& f, const std::string& s, float size) {
    return MeasureTextEx(f, s.c_str(), size, 0).x;
}
inline void textCenter(const Font& f, const std::string& s, float cx, float y, float size, Color c) {
    text(f, s, cx - textWidth(f, s, size) / 2, y, size, c);
}
// Golgeli yazi (oyun ekranlari icin)
inline void textCenterShadow(const Font& f, const std::string& s, float cx, float y, float size, Color c) {
    textCenter(f, s, cx + 3, y + 3, size, { 0, 0, 0, 160 });
    textCenter(f, s, cx, y, size, c);
}

inline Color withAlpha(Color c, float a) { return ColorAlpha(c, std::clamp(a, 0.f, 1.f)); }
inline Color lighten(Color c, float f) { return ColorBrightness(c, f); }
inline bool inside(Vector2 p, Rectangle r) { return CheckCollisionPointRec(p, r); }

// Geri: Esc ya da kumandada B
inline bool backPressed() {
    return IsKeyPressed(KEY_ESCAPE) || (IsGamepadAvailable(0) && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT));
}

// --- El imleci + secim sistemi ---
// Kinect'teki gibi: elini kaldirinca ekranda imlec belirir, bir seyin ustunde tutunca halka dolar ve secilir.
// Fare de calisir: tiklamak aninda secer.
class Ui {
public:
    static constexpr float HOLD = 1.0f;
    static constexpr float SETTLE = 1.0f;      // halka dolmaya baslamadan once elin durmasi icin sure
    static constexpr float SLOW = 450.f;       // bu hizin (piksel/sn) ustunde halka dolmaz: gecip giden el secim yapmasin
    static constexpr float REARM = 90.f;       // secimden sonra el bu kadar hareket etmeden yeni secim baslamaz

    // Imleci yoneten el: 0 = otomatik (hangisi yukaridaysa), 1 = sol el, 2 = sag el
    enum HandMode { HAND_AUTO = 0, HAND_LEFT = 1, HAND_RIGHT = 2 };
    static const char* handModeName(int m) {
        switch (std::clamp(m, 0, 2)) {
        case 1:  return T("Sol el", "Left hand");
        case 2:  return T("Sağ el", "Right hand");
        default: return T("Otomatik", "Automatic");
        }
    }
    void setHandMode(int m) { handMode_ = std::clamp(m, 0, 2); }

    void begin(float dt, const Skeleton& norm) {
        dt_ = dt;
        blocked_ = false;
        claimed_ = false;
        clicked_ = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

        // Fare gercekten hareket ettiyse bir sure fare imlecini kullan
        Vector2 m = GetMousePosition();
        if (std::fabs(m.x - lastMouse_.x) + std::fabs(m.y - lastMouse_.y) > 6.f) mouseTime_ = 2.5f;
        lastMouse_ = m;
        mouseTime_ = (std::max)(0.f, mouseTime_ - dt);

        Vector2 target{};
        bool found = norm.valid && pickHand(norm, target);
        if (found) {
            lostTime_ = 0;
            if (!handSeen_) { handPos_ = target; filtered_ = target; }
            // Uyarlanir yumusatma (One Euro mantigi): el yavasken cok yumusak (titreme yok),
            // hizliyken az yumusak (gecikme yok)
            float dx = target.x - filtered_.x, dy = target.y - filtered_.y;
            float raw = std::sqrt(dx * dx + dy * dy) / (std::max)(dt, 0.001f);   // piksel/sn
            speed_ += (raw - speed_) * 0.25f;          // hiz tahminini de yumusat: tek karelik titreme hizli sayilmasin
            float alpha = std::clamp(0.05f + (speed_ - 400.f) / 5000.f, 0.05f, 0.65f);
            filtered_.x += dx * alpha;
            filtered_.y += dy * alpha;
            handPos_ = filtered_;
            handSeen_ = true;
        } else if (handSeen_) {
            // Takip bir anlik koptuysa imleci hemen kaybetme
            lostTime_ += dt;
            if (lostTime_ > 0.5f) { handSeen_ = false; activeHand_ = -1; }
        }
        handActive_ = handSeen_ && mouseTime_ <= 0.f;
        if (!armed_) {
            float ax = handPos_.x - armPos_.x, ay = handPos_.y - armPos_.y;
            if (!handActive_ || ax * ax + ay * ay > REARM * REARM) armed_ = true;
        }
        cursor_ = handActive_ ? handPos_ : m;
        updatePad(dt, m);
    }

    // --- Kumanda (Xbox/PC): yon tuslari veya sol cubukla odak, A ile sec, B ile geri ---
    // Bir onceki karede secilebilir ogelerin listesi tutulur; yon basilinca o yondeki en yakin ogeye gecilir.
    // Kumanda kullanilirken odaklanan ogenin ortasi "imlec" sayilir: cerceve ve secim mevcut sistemle calisir.
    void updatePad(float dt, Vector2 mouse) {
        lastItems_.swap(items_);
        items_.clear();
        padA_ = false;
        if (!IsGamepadAvailable(0)) { padMode_ = false; return; }
        int dir = -1;   // 0 sol, 1 sag, 2 yukari, 3 asagi
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) dir = 0;
        else if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) dir = 1;
        else if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP)) dir = 2;
        else if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN)) dir = 3;
        // sol cubuk: esigi gecince bir adim, basili tutunca 0.35 sn sonra 0.15 sn'de bir tekrar
        float ax = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X), ay = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
        int sdir = -1;
        if (std::fabs(ax) > 0.55f || std::fabs(ay) > 0.55f) sdir = std::fabs(ax) > std::fabs(ay) ? (ax < 0 ? 0 : 1) : (ay < 0 ? 2 : 3);
        if (sdir >= 0) {
            if (sdir != stickDir_) { dir = sdir; stickRepeat_ = 0.35f; }
            else if ((stickRepeat_ -= dt) <= 0) { dir = sdir; stickRepeat_ = 0.15f; }
        }
        stickDir_ = sdir;
        bool a = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        if (dir >= 0 || a) padMode_ = true;
        // el ya da fare hareket edince kumanda modu biter
        if (handActive_ || mouseTime_ > 0.f) padMode_ = false;
        if (!padMode_) return;
        if (lastItems_.empty()) return;
        const PadItem* cur = nullptr;
        for (const auto& it : lastItems_) if (it.id == focusId_) cur = &it;
        if (!cur) {   // odak yoksa: en ust-soldaki oge
            cur = &lastItems_[0];
            for (const auto& it : lastItems_)
                if (it.r.y + it.r.x * 0.3f < cur->r.y + cur->r.x * 0.3f) cur = &it;
            focusId_ = cur->id;
        } else if (dir >= 0) {
            Vector2 c = { cur->r.x + cur->r.width / 2, cur->r.y + cur->r.height / 2 };
            const Vector2 dv[4] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
            float best = 1e9f; const PadItem* pick = nullptr;
            for (const auto& it : lastItems_) {
                if (it.id == cur->id) continue;
                Vector2 o = { it.r.x + it.r.width / 2 - c.x, it.r.y + it.r.height / 2 - c.y };
                float along = o.x * dv[dir].x + o.y * dv[dir].y;
                if (along <= 4.f) continue;
                float across = std::fabs(o.x * dv[dir].y - o.y * dv[dir].x);
                float score = along + across * 2.2f;   // ayni hizadakiler oncelikli
                if (score < best) { best = score; pick = &it; }
            }
            if (pick) { cur = pick; focusId_ = pick->id; }
        }
        padA_ = a;
        cursor_ = { cur->r.x + cur->r.width / 2, cur->r.y + cur->r.height / 2 };
        (void)mouse;
    }
    bool padMode() const { return padMode_; }

    // Bir alan secildi mi? (el ile tutma ya da fare tiklamasi). id her oge icin benzersiz olmali.
    // Onay penceresi acikken arkadaki ogeler tepki vermesin
    void setBlocked(bool b) { blocked_ = b; }

    bool select(const std::string& id, Rectangle r, float hold = HOLD) {
        if (blocked_) return false;
        items_.push_back({ id, r });
        if (padMode_) {
            if (id == focusId_ && padA_) { padA_ = false; return true; }
            return false;
        }
        // Ustunde durulan oge biraz daha genis sayilir: kenarda titreyen el halkayi sifirlamasin
        bool current = hoverId_ == id;
        Rectangle hit = current ? Rectangle{ r.x - 24, r.y - 24, r.width + 48, r.height + 48 } : r;
        if (!inside(cursor_, hit)) return false;
        claimed_ = true;
        if (clicked_ && !handActive_) { clicked_ = false; hoverId_.clear(); return true; }
        if (!handActive_) return false;
        // Az once bir sey secildiyse: el yerinden oynamadan yeni ekrandaki ogeyi secme
        if (!armed_) return false;
        if (!current) { hoverId_ = id; holdTime_ = -SETTLE; holdMax_ = hold; }
        if (speed_ < SLOW) holdTime_ += dt_;      // el hizla geciyorsa halka dolmaz
        graceTime_ = 0;
        if (holdTime_ >= hold) {
            hoverId_.clear(); holdTime_ = 0;
            armed_ = false; armPos_ = cursor_;
            return true;
        }
        return false;
    }
    bool hovered(Rectangle r) const { return !blocked_ && inside(cursor_, r); }

    // Imlec ogeden kisa sure (0.25 sn) cikip geri donerse ilerleme kaybolmasin
    void end() {
        if (claimed_) return;
        graceTime_ += dt_;
        if (graceTime_ > 0.25f) { hoverId_.clear(); holdTime_ = 0; graceTime_ = 0; }
    }

    // Imleci ciz (en son, her seyin ustune): Kinect'teki gibi yari saydam beyaz bir el
    void drawCursor() const {
        if (!handActive_) return;
        Vector2 p = cursor_;
        bool leftHand = activeHand_ == 0;
        const RenderTexture2D& rt = handTexture();
        if (rt.id != 0) {
            // El tek parca doku olarak basilir: yari saydamlikta parcalar ust uste binip koyu iz birakmaz
            Rectangle src = { 0, 0, leftHand ? -128.f : 128.f, -128.f };   // render dokusu ters, sol el aynali
            const float sz = 60.f;
            Rectangle dst = { p.x - sz / 2, p.y - sz * 72.f / 128.f, sz, sz };
            DrawTexturePro(rt.texture, src, { dst.x + 3, dst.y + 4, sz, sz }, { 0, 0 }, 0, { 0, 0, 0, 70 });   // golge
            DrawTexturePro(rt.texture, src, dst, { 0, 0 }, 0, { 255, 255, 255, 205 });
        } else {
            drawHandShape(p, 1.f, { 255, 255, 255, 205 }, leftHand);
        }
        if (!hoverId_.empty() && holdMax_ > 0 && holdTime_ > 0) {
            float a = std::clamp(holdTime_ / holdMax_, 0.f, 1.f);
            DrawRing(p, 40, 46, -90, 270, 48, { 255, 255, 255, 60 });
            DrawRing(p, 40, 46, -90, -90 + 360 * a, 48, { 255, 255, 255, 235 });
        }
    }

    // El imleci dokusu: pencere acildiktan sonra, ana dongu baslamadan bir kez cagrilir
    static RenderTexture2D& handTexture() { static RenderTexture2D rt{}; return rt; }
    static void buildHandTexture() {
        RenderTexture2D& rt = handTexture();
        rt = LoadRenderTexture(128, 128);
        SetTextureFilter(rt.texture, TEXTURE_FILTER_BILINEAR);
        BeginTextureMode(rt);
        ClearBackground(BLANK);
        drawHandShape({ 64, 72 }, 2.15f, WHITE, false);
        EndTextureMode();
    }

    // Acik el silueti: avuc + 4 parmak + basparmak. leftHand ise basparmak diger tarafta.
    static void drawHandShape(Vector2 c, float k, Color col, bool leftHand) {
        float d = leftHand ? 1.f : -1.f;   // basparmagin yonu
        // avuc
        DrawRectangleRounded({ c.x - 13 * k, c.y - 6 * k, 26 * k, 24 * k }, 0.55f, 10, col);
        // parmaklar (orta parmaklar daha uzun)
        const float fx[] = { -11.5f, -4.f, 3.5f, 11.f }, fl[] = { 15.f, 21.f, 20.f, 15.f };
        for (int i = 0; i < 4; ++i) {
            float x = c.x + fx[i] * k * (leftHand ? -1.f : 1.f);
            DrawRectangleRounded({ x - 3.2f * k, c.y - 6 * k - fl[i] * k, 6.4f * k, fl[i] * k + 6 * k }, 1.f, 8, col);
        }
        // basparmak: avucun yanindan disari egik
        Vector2 a = { c.x + d * 11 * k, c.y + 8 * k }, b = { c.x + d * 22 * k, c.y - 4 * k };
        DrawLineEx(a, b, 7 * k, col);
        DrawCircleV(b, 3.5f * k, col);
    }

    Vector2 cursor() const { return cursor_; }
    bool handActive() const { return handActive_; }

private:
    // Hangi el imleci yonetiyor (-1 yok, 0 sol, 1 sag) ve o elin "etkilesim kutusu"na gore ekran konumu.
    // Otomatik modda el, digeri belirgin sekilde daha yukari kalkmadikca degismez (imlec ziplamasin).
    bool pickHand(const Skeleton& n, Vector2& out) {
        const float t = (std::max)(n.torso(), 0.05f);
        // Imlec ancak el kaldirilinca cikar (Kinect'teki gibi): dinlenirken ekranin altinda sahipsiz bir el durmasin.
        // Kalibrasyon varsa, olculen alt noktanin biraz altina kadar izin verilir.
        float activeLimit = cal_.valid ? (std::min)(cal_.br.y + 0.2f, 0.95f) : 0.75f;   // omuz merkezine gore, govde birimi
        auto usable = [&](Joint j) {
            return n[j].state != TrackState::NotTracked && (n[j].y - n[ShoulderCenter].y) / t < activeLimit;
        };
        bool l = usable(WristLeft) && handMode_ != HAND_RIGHT;
        bool r = usable(WristRight) && handMode_ != HAND_LEFT;
        if (!l && !r) return false;

        int want = activeHand_;
        if (want == 0 && !l) want = -1;
        if (want == 1 && !r) want = -1;
        if (want < 0) want = (l && r) ? (n[WristLeft].y < n[WristRight].y ? 0 : 1) : (l ? 0 : 1);
        else if (l && r) {
            // Diger el, aktif elden en az 0.35 govde boyu yukaridaysa gecis yap
            Joint other = want == 0 ? WristRight : WristLeft, cur = want == 0 ? WristLeft : WristRight;
            if (n[other].y < n[cur].y - t * 0.35f) want = 1 - want;
        }
        if (want != activeHand_) handSeen_ = false;   // el degisti: yumusatmayi yeni konumdan baslat
        activeHand_ = want;

        float u, v;
        Vector2 rel = handRel(n, want);
        if (cal_.valid) {
            // Kalibrasyon: oyuncunun kendi rahat alani ekranin tamamina eslenir.
            // Diger elle olculduyse yatay eksen aynalanir.
            float tlx = cal_.tl.x, brx = cal_.br.x;
            if (want != cal_.side) { tlx = -cal_.br.x; brx = -cal_.tl.x; }
            u = (rel.x - tlx) / (brx - tlx);
            v = (rel.y - cal_.tl.y) / (cal_.br.y - cal_.tl.y);
        } else {
            // Varsayilan: Kinect'teki gibi her elin kendi omzu etrafinda bir etkilesim kutusu
            float side = want == 0 ? -1.f : 1.f;
            u = 0.5f + (rel.x - side * 0.2f) / 1.5f;
            v = 0.5f + (rel.y - 0.15f) / 1.1f;
        }
        out = { std::clamp(u, 0.f, 1.f) * VW, std::clamp(v, 0.f, 1.f) * VH };
        return true;
    }

public:
    // Elin, kendi omzuna gore konumu (govde boyu biriminde). y icin omuz merkezi referans.
    // Bilek kullanilir: "el" noktasi dirsek->bilek cizgisinin uzatilmasiyla tahmin edildigi icin titremeyi buyutur.
    static Vector2 handRel(const Skeleton& n, int side) {
        const float t = (std::max)(n.torso(), 0.05f);
        const JointPos& hand = n[side == 0 ? WristLeft : WristRight];
        const JointPos& sh = n[side == 0 ? ShoulderLeft : ShoulderRight];
        return { (hand.x - sh.x) / t, (hand.y - n[ShoulderCenter].y) / t };
    }
    struct Calibration { bool valid = false; int side = 1; Vector2 tl{}, br{}; };
    void setCalibration(const Calibration& c) { cal_ = c; }
    int activeHand() const { return activeHand_; }

private:
    Calibration cal_;

    int handMode_ = HAND_AUTO, activeHand_ = -1;
    float lostTime_ = 0, graceTime_ = 0, speed_ = 0;
    bool blocked_ = false;
    Vector2 filtered_{};
    float dt_ = 0, holdTime_ = 0, holdMax_ = HOLD, mouseTime_ = 0;
    bool armed_ = true;
    Vector2 armPos_{};
    bool claimed_ = false, clicked_ = false, handActive_ = false, handSeen_ = false;
    std::string hoverId_;
    Vector2 cursor_{}, handPos_{}, lastMouse_{};
    struct PadItem { std::string id; Rectangle r; };
    std::vector<PadItem> items_, lastItems_;
    std::string focusId_;
    bool padMode_ = false, padA_ = false;
    int stickDir_ = -1;
    float stickRepeat_ = 0;
};

// --- Basit cizim ikonlari (tum ikonlar koddan cizilir) ---
enum class Icon { None, Games, Store, Settings, Camera, Avatar, Power, Color, Play, Hand, Reset, Target, Phone, Globe, Mic };

inline void drawIcon(Icon icon, Vector2 c, float s, Color col) {
    switch (icon) {
    case Icon::Games:   // 4 kare
        for (int i = 0; i < 4; ++i)
            DrawRectangleRec({ c.x - s * 0.5f + (i % 2) * s * 0.55f, c.y - s * 0.5f + (i / 2) * s * 0.55f, s * 0.45f, s * 0.45f }, col);
        break;
    case Icon::Store: { // canta
        DrawRectangleRec({ c.x - s * 0.45f, c.y - s * 0.2f, s * 0.9f, s * 0.7f }, col);
        DrawRing({ c.x, c.y - s * 0.2f }, s * 0.18f, s * 0.26f, 180, 360, 24, col);
        break; }
    case Icon::Settings: { // disli
        DrawRing(c, s * 0.18f, s * 0.36f, 0, 360, 32, col);
        for (int i = 0; i < 8; ++i) {
            float a = i * PI / 4;
            Vector2 a1 = { c.x + std::cos(a) * s * 0.3f, c.y + std::sin(a) * s * 0.3f };
            Vector2 a2 = { c.x + std::cos(a) * s * 0.48f, c.y + std::sin(a) * s * 0.48f };
            DrawLineEx(a1, a2, s * 0.16f, col);
        }
        break; }
    case Icon::Camera:
        DrawRectangleRounded({ c.x - s * 0.5f, c.y - s * 0.3f, s * 0.75f, s * 0.6f }, 0.25f, 8, col);
        DrawTriangle({ c.x + s * 0.25f, c.y }, { c.x + s * 0.5f, c.y + s * 0.25f }, { c.x + s * 0.5f, c.y - s * 0.25f }, col);
        break;
    case Icon::Avatar:
        DrawCircleV({ c.x, c.y - s * 0.22f }, s * 0.22f, col);
        DrawCircleSector({ c.x, c.y + s * 0.42f }, s * 0.42f, 180, 360, 32, col);
        break;
    case Icon::Power:
        DrawRing(c, s * 0.3f, s * 0.4f, -60, 240, 32, col);
        DrawLineEx({ c.x, c.y - s * 0.5f }, { c.x, c.y - s * 0.05f }, s * 0.1f, col);
        break;
    case Icon::Color:
        for (int i = 0; i < 3; ++i)
            DrawCircleV({ c.x - s * 0.25f + i * s * 0.25f, c.y + (i == 1 ? -s * 0.2f : s * 0.1f) }, s * 0.22f,
                        ColorAlpha(col, 0.55f + i * 0.15f));
        break;
    case Icon::Play:
        DrawTriangle({ c.x - s * 0.3f, c.y - s * 0.4f }, { c.x - s * 0.3f, c.y + s * 0.4f }, { c.x + s * 0.4f, c.y }, col);
        break;
    case Icon::Hand:    // avuc + 4 parmak + basparmak
        DrawRectangleRounded({ c.x - s * 0.3f, c.y - s * 0.05f, s * 0.6f, s * 0.5f }, 0.4f, 8, col);
        for (int i = 0; i < 4; ++i)
            DrawRectangleRounded({ c.x - s * 0.3f + i * s * 0.155f, c.y - s * 0.45f + (i == 0 || i == 3 ? s * 0.08f : 0), s * 0.13f, s * 0.5f }, 0.5f, 6, col);
        DrawLineEx({ c.x - s * 0.25f, c.y + s * 0.15f }, { c.x - s * 0.48f, c.y - s * 0.08f }, s * 0.13f, col);
        break;
    case Icon::Target:  // hedef: kalibrasyon
        DrawRing(c, s * 0.34f, s * 0.44f, 0, 360, 40, col);
        DrawRing(c, s * 0.14f, s * 0.23f, 0, 360, 32, col);
        DrawRectangleRec({ c.x - s * 0.04f, c.y - s * 0.6f, s * 0.08f, s * 0.26f }, col);
        DrawRectangleRec({ c.x - s * 0.04f, c.y + s * 0.34f, s * 0.08f, s * 0.26f }, col);
        DrawRectangleRec({ c.x - s * 0.6f, c.y - s * 0.04f, s * 0.26f, s * 0.08f }, col);
        DrawRectangleRec({ c.x + s * 0.34f, c.y - s * 0.04f, s * 0.26f, s * 0.08f }, col);
        break;
    case Icon::Phone:   // telefon + kamera gozu
        DrawRectangleRounded({ c.x - s * 0.27f, c.y - s * 0.5f, s * 0.54f, s * 1.0f }, 0.25f, 8, col);
        DrawRectangleRounded({ c.x - s * 0.2f, c.y - s * 0.36f, s * 0.4f, s * 0.68f }, 0.1f, 6, ColorAlpha(BLACK, 0.35f));
        DrawCircleV({ c.x, c.y - s * 0.43f }, s * 0.035f, ColorAlpha(BLACK, 0.5f));
        DrawRing({ c.x, c.y - s * 0.02f }, s * 0.08f, s * 0.13f, 0, 360, 24, col);
        break;
    case Icon::Globe:   // dunya: dil
        DrawRing(c, s * 0.4f, s * 0.48f, 0, 360, 40, col);
        DrawRing(c, s * 0.0f, s * 0.04f, 0, 360, 8, col);
        DrawEllipseLines(static_cast<int>(c.x), static_cast<int>(c.y), s * 0.2f, s * 0.44f, col);
        DrawEllipseLines(static_cast<int>(c.x), static_cast<int>(c.y), s * 0.21f, s * 0.45f, col);
        DrawRectangleRec({ c.x - s * 0.44f, c.y - s * 0.025f, s * 0.88f, s * 0.05f }, col);
        DrawRectangleRec({ c.x - s * 0.025f, c.y - s * 0.44f, s * 0.05f, s * 0.88f }, col);
        DrawRectangleRec({ c.x - s * 0.36f, c.y - s * 0.24f, s * 0.72f, s * 0.04f }, col);
        DrawRectangleRec({ c.x - s * 0.36f, c.y + s * 0.2f, s * 0.72f, s * 0.04f }, col);
        break;
    case Icon::Mic:     // mikrofon: sesli komut
        DrawRectangleRounded({ c.x - s * 0.17f, c.y - s * 0.52f, s * 0.34f, s * 0.62f }, 1.f, 12, col);
        DrawRing({ c.x, c.y - s * 0.12f }, s * 0.26f, s * 0.33f, 0, 180, 24, col);
        DrawRectangleRec({ c.x - s * 0.035f, c.y + s * 0.2f, s * 0.07f, s * 0.2f }, col);
        DrawRectangleRec({ c.x - s * 0.2f, c.y + s * 0.38f, s * 0.4f, s * 0.07f }, col);
        break;
    case Icon::Reset:   // geri donen ok
        DrawRing(c, s * 0.3f, s * 0.41f, 40, 330, 32, col);
        DrawTriangle({ c.x + s * 0.18f, c.y - s * 0.52f }, { c.x + s * 0.18f, c.y - s * 0.08f }, { c.x + s * 0.52f, c.y - s * 0.3f }, col);
        DrawTriangle({ c.x + s * 0.18f, c.y - s * 0.52f }, { c.x + s * 0.52f, c.y - s * 0.3f }, { c.x + s * 0.18f, c.y - s * 0.08f }, col);
        break;
    default: break;
    }
}

// Metro kutusu: duz renk, ortada ikon, sol altta yazi. Ustundeyken beyaz cerceve.
inline void drawTile(const Fonts& f, Rectangle r, Color bg, const std::string& label, Icon icon, bool hover,
                     float labelSize = 19) {
    DrawRectangleRec(r, hover ? lighten(bg, 0.12f) : bg);
    if (icon != Icon::None) drawIcon(icon, { r.x + r.width / 2, r.y + r.height / 2 - 10 }, (std::min)(r.width, r.height) * 0.32f, WHITE);
    if (!label.empty()) text(f.regular, label, r.x + 12, r.y + r.height - labelSize - 10, labelSize, WHITE);
    if (hover) DrawRectangleLinesEx({ r.x - 3, r.y - 3, r.width + 6, r.height + 6 }, 3, WHITE);
}
