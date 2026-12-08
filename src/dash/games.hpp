// Kinext 1.0 Dashboard - oyun altyapisi, oyun katalogu (magaza) ve koddan cizilen kapaklar
#pragma once
#include "avatar.hpp"
#include "fx.hpp"
#include <map>
#include <random>
#include <string>
#include <vector>

struct GameContext {
    const Fonts& fonts;
    Ui& ui;
    Color accent;
    int avatar;
    float dt;
    const Skeleton& body;     // 0-1, aynalanmis iskelet
    float time;               // toplam sure (animasyonlar icin)
    int hand = 0;             // ayarlardaki kontrol eli: 0 otomatik, 1 sol, 2 sag
    // Iki kisilik mod: body ekranda soldaki (1. oyuncu), body2 sagdaki (2. oyuncu)
    const Skeleton* body2 = nullptr;
    int players = 1;
    bool seated = false;      // oturarak oyna: bacak/kalca kullanilmaz
};

enum class GameAction { None, Restart, Exit };

class Game {
public:
    virtual ~Game() = default;
    virtual void reset() = 0;
    // Iki kisilik mod destegi (kamerada iki kisi): oyun destekliyorsa secim ekrani cikar
    virtual bool supportsTwoPlayers() const { return false; }
    virtual void setPlayers(int n) { (void)n; }
    // Sirayla oynanan oyunlar: iki kisi ayni anda algilanmaz, sirasi gelen kollarini yana acip devralir
    virtual bool takesTurns() const { return false; }
    virtual int turnPlayer() const { return 0; }
    // bot rakibin zorlugu (0 kolay, 1 orta, 2 zor); oyuncu sayisi ekraninda secilir
    virtual bool hasLevels() const { return false; }
    virtual void setLevel(int l) { (void)l; }
    virtual GameAction frame(GameContext& c) = 0;
    virtual int score() const = 0;
    virtual bool finished() const = 0;
};

// --- Katalog: magazada gorunen tum oyunlar ---
struct GameInfo {
    const char* id;
    const char* titleTr; const char* titleEn;
    const char* descTr;  const char* descEn;
    bool installed;
    const char* title() const { return T(titleTr, titleEn); }
    const char* desc() const { return T(descTr, descEn); }
};
inline const std::vector<GameInfo>& catalog() {
    static const std::vector<GameInfo> list = {
        { "balloon", "Balon Patlat", "Balloon Pop",  "Yükselen balonları ellerinle patlat", "Pop balloons with your hands", true  },
        { "dodge",   "Engelden Kaç", "Dodge",        "Sağa sola kayarak bloklardan kaç",    "Lean left and right to dodge", true  },
        { "bowling", "Bowling",      "Bowling",      "Kolunu savur, lobutları devir",       "Swing your arm, knock pins down",     true  },
        { "tabletennis", "Masa Tenisi", "Table Tennis", "Raketini savur, rakibini geç",     "Swing your paddle, beat your rival",  true  },
        { "archery", "Okçuluk", "Archery", "Yayını ger, nişan al, tam ortadan vur", "Draw your bow, aim, hit the bullseye", true  },
        { "aeroroad", "Aero Road", "Aero Road", "Hayali direksiyonla sür, sonunda paralel park et", "Steer an imaginary wheel, then parallel park", true  },
    };
    return list;
}
inline const GameInfo* findGame(const std::string& id) {
    for (const auto& g : catalog()) if (id == g.id) return &g;
    return nullptr;
}

// --- Kapak gorselleri: her oyun icin koddan cizilmis kucuk bir sahne ---
// Oyun kapagi resmi (assets/art/<id>.png): kendi karakterlerimizle cizilmis aksiyon sahnesi.
// Resim yoksa asagidaki cizim kullanilir.
inline const Texture2D* coverArt(const std::string& id) {
    static std::map<std::string, Texture2D> cache;
    auto it = cache.find(id);
    if (it == cache.end()) {
        Texture2D t{};
        std::string path = "assets/art/" + id + ".png";
        if (FileExists(path.c_str())) { t = LoadTexture(path.c_str()); if (t.id) SetTextureFilter(t, TEXTURE_FILTER_BILINEAR); }
        it = cache.emplace(id, t).first;
    }
    return it->second.id ? &it->second : nullptr;
}
// Resmi kutuya tasmadan, kirparak doldur (cover)
inline void drawArtFill(const Texture2D& t, Rectangle r, Color tint = WHITE) {
    const float sa = (float)t.width / t.height, ra = r.width / r.height;
    Rectangle src = { 0, 0, (float)t.width, (float)t.height };
    if (sa > ra) { src.width = t.height * ra; src.x = (t.width - src.width) / 2; }
    else { src.height = t.width / ra; src.y = (t.height - src.height) * 0.35f; }
    DrawTexturePro(t, src, r, { 0, 0 }, 0, tint);
}
inline void drawCover(const std::string& id, Rectangle r, float time, Color accent) {
    if (const Texture2D* art = coverArt(id)) { drawArtFill(*art, r); return; }
    auto rx = [&](float f) { return r.x + r.width * f; };
    auto ry = [&](float f) { return r.y + r.height * f; };
    float u = (std::min)(r.width, r.height);
    if (id == "balloon") {
        DrawRectangleGradientV(static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.width), static_cast<int>(r.height), { 90, 170, 240, 255 }, { 200, 230, 255, 255 });
        const Color cols[] = { {230, 60, 70, 255}, {250, 200, 40, 255}, {80, 200, 90, 255}, {200, 90, 210, 255}, {40, 140, 235, 255} };
        const float px[] = { 0.18f, 0.38f, 0.58f, 0.76f, 0.9f }, py[] = { 0.55f, 0.35f, 0.6f, 0.3f, 0.65f };
        for (int i = 0; i < 5; ++i) {
            float bob = std::sin(time * 1.5f + i) * u * 0.02f;
            Vector2 c = { rx(px[i]), ry(py[i]) + bob };
            float br = u * 0.11f;
            DrawLineEx({ c.x, c.y + br }, { c.x + 3, c.y + br * 2.2f }, 2, { 255, 255, 255, 200 });
            DrawEllipse(static_cast<int>(c.x), static_cast<int>(c.y), br, br * 1.15f, cols[i]);
            DrawCircleV({ c.x - br * 0.35f, c.y - br * 0.45f }, br * 0.18f, { 255, 255, 255, 200 });
        }
        DrawRectangleRec({ r.x, ry(0.86f), r.width, r.height * 0.14f }, { 110, 190, 90, 255 });
    } else if (id == "dodge") {
        DrawRectangleRec(r, { 25, 28, 40, 255 });
        for (int i = 1; i < 3; ++i) DrawLineEx({ rx(i / 3.f), r.y }, { rx(i / 3.f), r.y + r.height }, 2, { 255, 255, 255, 60 });
        float off = std::fmod(time * 0.25f, 1.f);
        const int lanes[] = { 0, 2, 1, 0 };
        for (int i = 0; i < 4; ++i) {
            float y = std::fmod(off + i * 0.3f, 1.2f) - 0.2f;
            Rectangle b = GetCollisionRec(r, { rx(lanes[i] / 3.f + 0.04f), ry(y), r.width / 3.f * 0.75f, r.height * 0.14f });
            if (b.width > 0 && b.height > 0) DrawRectangleRec(b, { 220, 60, 60, 255 });   // kutunun disina tasmasin
        }
        DrawRectangleRounded({ rx(1 / 3.f + 0.09f), ry(0.74f), r.width / 3.f * 0.45f, r.height * 0.2f }, 0.3f, 6, { 80, 220, 110, 255 });
    } else if (id == "bowling") {
        DrawRectangleGradientV(static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.width), static_cast<int>(r.height), { 60, 40, 30, 255 }, { 170, 120, 70, 255 });
        for (int row = 0; row < 3; ++row)
            for (int i = 0; i <= row; ++i) {
                Vector2 p = { rx(0.5f + (i - row / 2.f) * 0.09f), ry(0.25f + row * 0.12f) };
                DrawEllipse(static_cast<int>(p.x), static_cast<int>(p.y), u * 0.035f, u * 0.08f, WHITE);
                DrawRectangleRec({ p.x - u * 0.03f, p.y - u * 0.03f, u * 0.06f, u * 0.015f }, RED);
            }
        DrawCircleV({ rx(0.5f), ry(0.8f) }, u * 0.12f, { 30, 60, 160, 255 });
    } else if (id == "tabletennis") {
        DrawRectangleGradientV(static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.width), static_cast<int>(r.height), { 60, 150, 235, 255 }, { 30, 100, 200, 255 });
        DrawRectangleRec({ rx(0.12f), ry(0.55f), r.width * 0.76f, r.height * 0.18f }, { 30, 90, 50, 255 });
        DrawRectangleLinesEx({ rx(0.12f), ry(0.55f), r.width * 0.76f, r.height * 0.18f }, u * 0.012f, WHITE);
        DrawRectangleRec({ rx(0.495f), ry(0.47f), u * 0.012f, r.height * 0.26f }, WHITE);
        DrawCircleV({ rx(0.68f), ry(0.34f) }, u * 0.12f, { 200, 40, 50, 255 });
        DrawLineEx({ rx(0.68f), ry(0.34f) }, { rx(0.8f), ry(0.5f) }, u * 0.04f, { 210, 170, 110, 255 });
        DrawCircleV({ rx(0.35f), ry(0.3f) }, u * 0.035f, WHITE);
    } else if (id == "golf") {
        DrawRectangleGradientV(static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.width), static_cast<int>(r.height), { 40, 140, 235, 255 }, { 170, 230, 255, 255 });
        DrawRectangleRec({ r.x, ry(0.7f), r.width, r.height * 0.3f }, { 120, 210, 80, 255 });
        DrawLineEx({ rx(0.6f), ry(0.72f) }, { rx(0.6f), ry(0.3f) }, u * 0.012f, WHITE);
        DrawTriangle({ rx(0.6f), ry(0.3f) }, { rx(0.6f), ry(0.42f) }, { rx(0.75f), ry(0.36f) }, { 255, 70, 120, 255 });
        DrawCircleV({ rx(0.35f), ry(0.62f) }, u * 0.04f, WHITE);
    } else if (id == "aeroroad") {
        DrawRectangleGradientV(static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.width), static_cast<int>(r.height), { 40, 160, 240, 255 }, { 180, 235, 255, 255 });
        DrawRectangleRec({ r.x, ry(0.62f), r.width, r.height * 0.38f }, { 120, 210, 80, 255 });
        DrawTriangle({ rx(0.47f), ry(0.62f) }, { rx(0.1f), r.y + r.height }, { rx(0.9f), r.y + r.height }, { 80, 86, 100, 255 });
        DrawRing({ rx(0.5f), ry(0.9f) }, u * 0.2f, u * 0.25f, 180, 360, 32, { 40, 44, 56, 255 });
        DrawCircleV({ rx(0.5f), ry(0.9f) }, u * 0.05f, { 60, 180, 240, 255 });
    } else if (id == "archery") {
        DrawRectangleGradientV(static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.width), static_cast<int>(r.height), { 40, 140, 235, 255 }, { 170, 230, 255, 255 });
        DrawRectangleRec({ r.x, ry(0.78f), r.width, r.height * 0.22f }, { 110, 200, 70, 255 });
        const Color rings[] = { { 248, 248, 250, 255 }, { 40, 44, 56, 255 }, { 30, 150, 240, 255 }, { 235, 50, 60, 255 }, { 255, 210, 40, 255 } };
        for (int i = 0; i < 5; ++i) DrawCircleV({ rx(0.5f), ry(0.48f) }, u * 0.22f * (1.f - i * 0.2f), rings[i]);
        DrawLineEx({ rx(0.2f), ry(0.75f) }, { rx(0.49f), ry(0.49f) }, u * 0.015f, { 235, 225, 205, 255 });
        DrawTriangle({ rx(0.2f), ry(0.75f) }, { rx(0.24f), ry(0.74f) }, { rx(0.22f), ry(0.69f) }, { 255, 70, 120, 255 });
    } else {
        DrawRectangleRec(r, accent);
    }
}

// --- Oyunlarin ortak parcalari ---
inline Rectangle centeredButton(float cx, float y, float w, float h) { return { cx - w / 2, y, w, h }; }

inline bool gameButton(GameContext& c, const std::string& id, Rectangle r, const std::string& label, Color bg) {
    bool hover = c.ui.hovered(r);
    DrawRectangleRec(r, hover ? lighten(bg, 0.15f) : bg);
    if (hover) DrawRectangleLinesEx({ r.x - 3, r.y - 3, r.width + 6, r.height + 6 }, 3, WHITE);
    textCenter(c.fonts.regular, label, r.x + r.width / 2, r.y + r.height / 2 - 16, 32, WHITE);
    return c.ui.select(id, r);
}

// Oyun sonu ekrani: basligi, puani, TEKRAR ve MENU butonlarini cizer
// Yukleme ekrani: Aero gokyuzu, oyun adi ve dolan cubuk (agir sahne kurulurken)
inline void loadingScreen(GameContext& c, float progress, const std::string& title) {
    DrawRectangleGradientV(0, 0, VW, VH, { 28, 118, 226, 255 }, { 178, 230, 255, 255 });
    textCenterShadow(c.fonts.bold, title, VW / 2.f, VH * 0.36f, 64, WHITE);
    const float w = 520, x = VW / 2.f - w / 2, y = VH * 0.55f;
    DrawRectangleRounded({ x, y, w, 22 }, 1.f, 12, { 255, 255, 255, 90 });
    DrawRectangleRounded({ x, y, (std::max)(22.f, w * std::clamp(progress, 0.f, 1.f)), 22 }, 1.f, 12, { 255, 255, 255, 235 });
    textCenter(c.fonts.regular, T("Yükleniyor...", "Loading...") + std::string("  ") + std::to_string(static_cast<int>(progress * 100)) + "%", VW / 2.f, y + 36, 26, WHITE);
}

inline GameAction resultScreen(GameContext& c, const std::string& title, int score, int best) {
    // Ekran yeni acildiysa (onceki karede cagrilmadiysa) giris animasyonu basla; rekorsa konfeti
    static fx::Layer fx;
    static float lastCall = -10.f, openT = 0, shown = 0, landT = 0;
    const bool record = score >= best && score > 0;
    if (c.time - lastCall > 0.3f) {
        fx.clear(); openT = 0; shown = 0; landT = 0;
        if (record) { fx.confettiBurst({ VW * 0.15f, VH + 10.f }, 60); fx.confettiBurst({ VW * 0.85f, VH + 10.f }, 60); fx.confetti(120); }
    }
    lastCall = c.time;
    openT += c.dt;
    fx.update(c.dt);
    // puan 0'dan yukari sayarak gelir
    shown = (std::min)(static_cast<float>(score), shown + (std::max)(1.f, score * 1.4f) * c.dt);
    const float in = std::clamp(openT / 0.35f, 0.f, 1.f), ease = 1.f - (1.f - in) * (1.f - in);
    DrawRectangle(0, 0, VW, VH, { 0, 0, 0, static_cast<unsigned char>(170 * ease) });
    if (record) fx::rays({ VW / 2.f, VH * 0.34f + 48 }, c.time, { 255, 215, 80, 255 }, ease * 0.8f, 420.f);
    textCenterShadow(c.fonts.light, title, VW / 2.f, VH * 0.2f - (1.f - ease) * 40.f, 72, ColorAlpha(WHITE, ease));
    const bool counting = static_cast<int>(shown) < score;
    landT = counting ? 0.f : landT + c.dt;
    float land = 1.f + (counting ? 0.f : (std::max)(0.f, 0.2f - landT) * 1.5f);   // sayma bitince kucuk bir zipla
    textCenterShadow(c.fonts.bold, std::to_string(static_cast<int>(shown)), VW / 2.f, VH * 0.34f + (96 - 96 * land) / 2, 96 * land, { 255, 215, 80, 255 });
    fx.draw(c.fonts);
    textCenter(c.fonts.regular, score >= best && score > 0 ? T("Yeni rekor!", "New record!") : T("En iyi: ", "Best: ") + std::to_string(best),
               VW / 2.f, VH * 0.52f, 28, { 220, 220, 230, 255 });
    if (gameButton(c, "res_again", { VW / 2.f - 290, VH * 0.64f, 270, 84 }, T("Tekrar", "Again"), c.accent)) return GameAction::Restart;
    if (gameButton(c, "res_menu", { VW / 2.f + 20, VH * 0.64f, 270, 84 }, T("Ana Sayfa", "Home"), { 70, 72, 80, 255 })) return GameAction::Exit;
    return GameAction::None;
}

inline void topBar(GameContext& c, const std::string& left, const std::string& mid, const std::string& right) {
    DrawRectangle(0, 0, VW, 64, { 0, 0, 0, 120 });
    text(c.fonts.bold, left, 28, 14, 34, { 255, 215, 80, 255 });
    textCenter(c.fonts.bold, mid, VW / 2.f, 12, 38, WHITE);
    text(c.fonts.regular, right, VW - 28 - textWidth(c.fonts.regular, right, 28), 18, 28, { 230, 230, 235, 255 });
}

inline void waitingForPlayer(GameContext& c) {
    DrawRectangle(0, VH / 2 - 60, VW, 120, { 0, 0, 0, 140 });
    textCenter(c.fonts.light, T("Kameranın önüne geç", "Step in front of the camera"), VW / 2.f, VH / 2.f - 30, 52, WHITE);
}
