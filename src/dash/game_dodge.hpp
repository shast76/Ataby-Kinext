// Kinext - Engelden Kac (3D): cicekli vadideki parlak yolda karsidan gelen cam bloklardan saga sola kayarak kac (3 can)
// Kamera oyuncunun arkasinda; bloklar uzaktan buyuyerek gelir.
#pragma once
#include "games.hpp"
#include "avatar3d.hpp"
#include "aero.hpp"

class DodgeGame : public Game {
public:
    explicit DodgeGame(int* best) : best_(best) {}

    void reset() override {
        blocks_.clear();
        time_ = 0; spawn_ = 1.2f; lives_ = 3; dodged_ = 0; over_ = false; flash_ = 0; travel_ = 0;
    }
    int score() const override { return dodged_ * 10 + static_cast<int>(time_); }
    bool finished() const override { return over_; }

    GameAction frame(GameContext& c) override {
        const float dt = c.dt;
        const bool present = c.body.valid;
        // Serit: kalcanin yatay konumu (ekranda sag = dunyada -x)
        if (present && c.body[HipCenter].state != TrackState::NotTracked) {
            lane_ = std::clamp(static_cast<int>(c.body[HipCenter].x * LANES), 0, LANES - 1);   // 0: ekranin solu
        }
        float targetX = laneX(lane_);
        px_ += (targetX - px_) * (std::min)(1.f, dt * 10.f);
        Vector3 root = { px_, 0, 0 };
        // maskot yolun ilerisine bakar; kalcanin yatay hareketi zaten seridi belirledigi icin govde merkezde
        Skeleton centered = c.body;
        if (present) { float dx = 0.5f - c.body[HipCenter].x; for (auto& j : centered.joints) j.x += dx; }
        Body3 body = present ? toWorld(centered, root, { -1, 0, 0 }, { 0, 0, 1 }, 0.48f)
                             : idleBody3(root, { -1, 0, 0 }, { 0, 0, 1 }, c.time, 0.48f);

        float speed = 9.f + 0.35f * time_;
        if (!over_ && present) {
            time_ += dt;
            travel_ += speed * dt;
            spawn_ -= dt;
            if (spawn_ <= 0) { spawnRow(); spawn_ = (std::max)(0.55f, 1.4f - time_ * 0.02f); }
            for (auto& b : blocks_) {
                float before = b.z;
                b.z -= speed * dt;
                bool crossing = before > 0.4f && b.z <= 0.4f;
                if (crossing && !b.done) {
                    b.done = true;
                    if (b.lane == lane_) { b.hit = true; --lives_; flash_ = 0.5f; shake_ = 0.4f; }
                    else ++dodged_;
                }
            }
            blocks_.erase(std::remove_if(blocks_.begin(), blocks_.end(), [](const Block& b) { return b.z < -6.f; }), blocks_.end());
            if (lives_ <= 0) { over_ = true; if (best_ && score() > *best_) *best_ = score(); }
        }
        flash_ = (std::max)(0.f, flash_ - dt);
        shake_ = (std::max)(0.f, shake_ - dt);

        // ---------------- cizim ----------------
        aero::beginKeepAlpha();
        aero::sky(c.time, 1080.f, 110.f);
        float sh = shake_ > 0 ? std::sin(c.time * 60.f) * shake_ * 0.15f : 0.f;
        Vector3 eye = { px_ * 0.5f + sh, 2.1f, -3.4f };
        Camera3D cam{ eye, { px_ * 0.3f, 0.9f, 8.f }, { 0, 1, 0 }, 58.f, CAMERA_PERSPECTIVE };
        auto& L = r3d::light();
        L.eye = eye; L.sun = Vector3Normalize({ 0.2f, 1.f, -0.4f }); L.fill = Vector3Normalize({ 0.f, 0.3f, 1.f });
        L.ambient = 0.55f; L.sunK = 0.55f; L.fillK = 0.22f; L.specK = 0.7f; L.shininess = 30.f;
        L.fogColor = { 178, 228, 255, 255 }; L.fogStart = 22.f; L.fogEnd = 70.f;
        if (!valley_.built()) {   // agir sahne: parca parca kurulur, bu sirada yukleme ekrani
            if (valley_.empty()) buildValley();
            Color keepFog = L.fogColor;
            L.fogColor.a = 0;   // kamera hareket ettigi icin sissiz pisirilir
            float prog = valley_.buildStep({ 0, 2.1f, -3.4f });
            L.fogColor = keepFog;
            if (!valley_.built()) { aero::endKeepAlpha(); loadingScreen(c, prog, T("Engelden Kaç", "Dodge")); return GameAction::None; }
        }

        r3d::beginScene(cam);
        drawRoad(c.accent);
        for (const auto& b : blocks_) {
            Vector3 p = { laneX(b.lane), 0.5f, b.z };
            static const Color cols[] = { { 0, 190, 230, 255 }, { 120, 220, 40, 255 }, { 255, 80, 150, 255 }, { 255, 160, 20, 255 } };
            r3d::shadow({ p.x, 0, b.z }, 0.6f, 0.25f);
            aero::glassBlock(p, { 0.9f, 1.0f, 0.62f }, cols[b.color % 4], b.hit);
        }
        drawAvatar3D(body, c.avatar, c.accent, eye);
        drawAvatarShadow(body);
        for (int i = 0; i < 6; ++i) {   // suzulen baloncuklar
            float t = std::fmod(c.time * 0.1f + i * 0.41f, 1.f);
            float side = i % 2 ? 1.f : -1.f;
            aero::bubble({ side * (2.4f + (i % 3) * 0.8f), 0.3f + t * 3.5f, 3.f + i * 2.5f - std::fmod(travel_, 3.f) }, 0.09f + (i % 3) * 0.04f);
        }
        r3d::endScene();
        aero::endKeepAlpha();

        if (flash_ > 0) DrawRectangle(0, 0, VW, VH, ColorAlpha(RED, flash_ * 0.7f));
        std::string hearts;
        for (int i = 0; i < 3; ++i) hearts += i < lives_ ? "● " : "○ ";
        topBar(c, T("Puan ", "Score ") + std::to_string(score()), "", T("Can ", "Lives ") + hearts);
        if (!present && !over_) waitingForPlayer(c);
        else if (time_ < 3.f && !over_) textCenterShadow(c.fonts.light, T("Sağa sola kayarak kaç!", "Lean left and right to dodge!"), VW / 2.f, VH * 0.2f, 46, WHITE);
        if (over_) return resultScreen(c, T("Oyun bitti!", "Game over!"), score(), best_ ? *best_ : score());
        return GameAction::None;
    }

private:
    struct Block { int lane; float z; bool done = false, hit = false; int color = 0; };
    static constexpr int LANES = 3;
    static float laneX(int lane) { return (1 - lane) * 1.1f; }   // 0: sol (ekran), 2: sag

    void spawnRow() {
        int a = static_cast<int>(rng_() % LANES);
        blocks_.push_back({ a, 45.f, false, false, static_cast<int>(rng_() % 4) });
        if (time_ > 20 && rng_() % 3 == 0) {   // 20 saniyeden sonra bazen iki serit (biri hep acik)
            int b = (a + 1 + static_cast<int>(rng_() % (LANES - 1))) % LANES;
            blocks_.push_back({ b, 45.f, false, false, static_cast<int>(rng_() % 4) });
        }
    }

    static constexpr float SEG = 36.f;   // tekrar eden vadi parcasinin boyu
    // Quaternius Nature Kit: yolun iki yaninda agac, cali, cicek ve cimen (bir parca, kayarak tekrarlanir)
    void buildValley() {
        valley_.clear();
        std::mt19937 r(5);
        auto U = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
        // hafif agaclar (CommonTree_1 cok agir: 6000+ ucgen); dis sira seyrek
        const char* trees[] = { "CommonTree_3", "CommonTree_5", "Pine_5", "Pine_5" };
        for (float side : { -1.f, 1.f }) {
            for (float z = 0; z < SEG; z += 6.f)
                valley_.add(trees[r() % 4], { side * U(4.6f, 6.f), 0, z + U(0, 3.f) }, U(0.42f, 0.55f), U(0, 6.28f));
            for (float z = 0; z < SEG; z += 12.f)
                valley_.add(trees[r() % 4], { side * U(8.f, 12.f), 0, z + U(0, 6.f) }, U(0.5f, 0.65f), U(0, 6.28f));
            for (float z = 0; z < SEG; z += 4.f)
                valley_.add("Bush_Common_Flowers", { side * U(3.2f, 4.2f), 0, z + U(0, 2.f) }, U(0.45f, 0.65f), U(0, 6.28f));
            const char* small[] = { "Flower_3_Group", "Flower_4_Group", "Grass_Common_Short", "Grass_Wispy_Tall", "Clover_1", "Fern_1" };
            const float scl[] = { 0.24f, 0.22f, 0.28f, 0.25f, 0.28f, 0.3f };
            for (int i = 0; i < 14; ++i) {
                int k = static_cast<int>(r() % 6);
                valley_.add(small[k], { side * U(2.15f, 3.4f), 0, U(0, SEG) }, scl[k] * U(0.8f, 1.2f), U(0, 6.28f));
            }
            valley_.add("Rock_Medium_2", { side * U(6.5f, 7.5f), 0, U(5, 30) }, 0.3f, U(0, 6.28f));
        }
    }

    void drawRoad(Color accent) {
        for (float z = -10; z < 80; z += 5)   // cimen (parcali: sis kose basina)
            for (float x = -40; x < 40; x += 10) r3d::ground(x, z, x + 10, z + 5, -0.02f, { 120, 205, 70, 255 });
        for (float z = -10; z < 80; z += 5) r3d::ground(-1.75f, z, 1.75f, z + 5, 0.f, { 214, 236, 250, 255 }, 0.9f);   // parlak acik mavi-beyaz yol
        // seritin isigi
        r3d::flatQuad({ laneX(lane_) - 0.55f, 0.003f, -1.5f }, { laneX(lane_) + 0.55f, 0.003f, -1.5f },
                      { laneX(lane_) + 0.55f, 0.003f, 30.f }, { laneX(lane_) - 0.55f, 0.003f, 30.f }, ColorAlpha(accent, 0.18f));
        // kayan serit cizgileri
        float off = std::fmod(travel_, 3.f);
        for (float x : { -0.55f, 0.55f })
            for (float z = -6.f - off; z < 70.f; z += 3.f)
                r3d::flatQuad({ x - 0.04f, 0.004f, z }, { x + 0.04f, 0.004f, z }, { x + 0.04f, 0.004f, z + 1.4f }, { x - 0.04f, 0.004f, z + 1.4f }, { 120, 190, 240, 220 });
        for (float x : { -1.72f, 1.72f }) r3d::flatQuad({ x - 0.06f, 0.004f, -10 }, { x + 0.06f, 0.004f, -10 }, { x + 0.06f, 0.004f, 80 }, { x - 0.06f, 0.004f, 80 }, { 40, 170, 240, 255 });
        // uzak tepeler ve bulutlar
        r3d::ellipsoid({ -18, -4.f, 85 }, { 26, 9, 10 }, { 95, 190, 70, 255 });
        r3d::ellipsoid({ 16, -4.5f, 90 }, { 28, 10, 10 }, { 85, 180, 65, 255 });
        for (int i = 0; i < 4; ++i) aero::cloud({ -30.f + i * 20.f + std::sin(i * 3.f) * 4.f, 13.f + (i % 2) * 3.f, 95.f }, 2.2f);
        // kayan vadi: parca kendi uzunlugunca tekrarlanir
        if (!r3d::hasTexModel("CommonTree_1")) return;
        float voff = std::fmod(travel_, SEG);
        for (float base = 0.f; base - voff < 66.f; base += SEG) {
            if (base - voff + SEG < -4.f) continue;   // tamamen kameranin arkasinda
            rlDrawRenderBatchActive();
            rlPushMatrix();
            rlTranslatef(0, 0, base - voff);
            valley_.draw();
            rlPopMatrix();
        }
    }

    r3d::Scenery valley_;
    int* best_;
    std::vector<Block> blocks_;
    std::mt19937 rng_{ std::random_device{}() };
    float time_ = 0, spawn_ = 0, flash_ = 0, shake_ = 0, px_ = 0, travel_ = 0;
    int lives_ = 3, dodged_ = 0, lane_ = 1;
    bool over_ = false;
};
