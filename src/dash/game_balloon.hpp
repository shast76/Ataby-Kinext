// Kinext - Balon Patlat (3D): parkta etrafinda yukselen balonlari ellerinle patlat (60 saniye)
// Kamera oyuncunun karsisinda (ayna gibi): saga uzanirsan maskot da ekranin sagina uzanir.
#pragma once
#include "games.hpp"
#include "avatar3d.hpp"
#include "aero.hpp"
#include "fx.hpp"

class BalloonGame : public Game {
public:
    explicit BalloonGame(int* best) : best_(best) {}

    void reset() override {
        balloons_.clear(); parts_.clear();
        time_ = 0; spawn_ = 0.6f; score_ = 0; missed_ = 0; over_ = false;
        combo_ = 0; comboT_ = 0; bump_ = 0; lastTick_ = -1; fx_.clear(); pending_.clear();
    }
    int score() const override { return score_; }
    bool finished() const override { return over_; }

    GameAction frame(GameContext& c) override {
        const float dt = c.dt;
        const bool present = c.body.valid;
        if (present) {
            float target = std::clamp(-(c.body[HipCenter].x - 0.5f) * 2.4f, -1.1f, 1.1f);
            px_ += (target - px_) * (std::min)(1.f, dt * 8.f);
        }
        Vector3 root = { px_, 0, 0 };
        // oyuncu kameraya bakiyor: ileri yonu -z
        Body3 body = present ? toWorld(c.body, root, { -1, 0, 0 }, { 0, 0, -1 }, 0.5f)
                             : idleBody3(root, { -1, 0, 0 }, { 0, 0, -1 }, c.time);

        if (!over_ && present) {
            time_ += dt;
            float progress = time_ / DURATION;
            spawn_ -= dt;
            if (spawn_ <= 0) { spawnBalloon(progress); spawn_ = (std::max)(0.32f, 0.95f - progress * 0.6f); }
            for (auto& b : balloons_) {
                b.p.y += b.speed * dt;
                b.p.x += std::sin(time_ * 1.7f + b.wobble) * 0.12f * dt;
            }
            for (auto it = balloons_.begin(); it != balloons_.end();) {
                bool popped = false;
                for (Joint j : { HandLeft, HandRight, WristLeft, WristRight }) {
                    Vector3 d = Vector3Subtract(body[j], it->p);
                    d.z *= 0.4f;   // derinlikte affedici: kamera derinligi olcemez
                    if (Vector3Length(d) < R + 0.12f) popped = true;
                }
                if (popped) {
                    // art arda patlatma: 0.9 sn icinde gelen her balon combo'yu buyutur, combo 3+ ise 2 puan
                    combo_ = comboT_ > 0 ? combo_ + 1 : 1; comboT_ = 0.9f;
                    int pts = combo_ >= 3 ? 2 : 1;
                    score_ += pts; bump_ = 1.f;
                    burst(it->p, it->color);
                    pending_.push_back({ it->p, it->color, pts, combo_ });
                    it = balloons_.erase(it);
                }
                else if (it->p.y > 3.2f) { ++missed_; it = balloons_.erase(it); }
                else ++it;
            }
            if (time_ >= DURATION) { over_ = true; if (best_ && score_ > *best_) *best_ = score_; }
        }
        comboT_ = (std::max)(0.f, comboT_ - dt);
        bump_ = (std::max)(0.f, bump_ - dt * 4.f);
        fx_.update(dt);
        for (auto& p : parts_) { p.p = Vector3Add(p.p, Vector3Scale(p.v, dt)); p.v.y -= 6.f * dt; p.life -= dt; }
        parts_.erase(std::remove_if(parts_.begin(), parts_.end(), [](const Part& p) { return p.life <= 0; }), parts_.end());

        // ---------------- cizim ----------------
        aero::beginKeepAlpha();
        aero::sky(c.time);
        Vector3 eye = { px_ * 0.3f, 1.3f, -3.4f };
        Camera3D cam{ eye, { px_ * 0.15f, 1.15f, 0 }, { 0, 1, 0 }, 52.f, CAMERA_PERSPECTIVE };
        auto& L = r3d::light();
        L.eye = eye; L.sun = Vector3Normalize({ 0.4f, 1.f, -0.7f }); L.fill = Vector3Normalize({ -0.6f, 0.4f, -0.4f });
        L.ambient = 0.55f; L.sunK = 0.55f; L.fillK = 0.2f; L.specK = 0.6f; L.shininess = 28.f;
        L.fogColor = { 178, 228, 255, 255 }; L.fogStart = 16.f; L.fogEnd = 48.f;
        if (!park_.built()) {   // agir sahne: parca parca kurulur, bu sirada yukleme ekrani
            if (park_.empty()) buildPark({ 0, 1.3f, -3.4f });
            Color keepFog = L.fogColor;
            
            float prog = park_.buildStep({ 0, 1.3f, -3.4f });
            L.fogColor = keepFog;
            if (!park_.built()) { aero::endKeepAlpha(); loadingScreen(c, prog, T("Balon Patlat", "Balloon Pop")); return GameAction::None; }
        }

        r3d::beginScene(cam);
        drawPark(c.time);
        drawAvatar3D(body, c.avatar, c.accent, eye);
        for (const auto& b : balloons_) aero::balloon(b.p, R, b.color, b.wobble, c.time);
        for (int i = 0; i < 7; ++i) {   // suzulen sabun baloncuklari
            float t = std::fmod(c.time * 0.12f + i * 0.37f, 1.f);
            aero::bubble({ -3.5f + i * 1.15f + std::sin(c.time * 0.8f + i) * 0.3f, -0.2f + t * 4.f, 1.5f + (i % 3) * 0.9f }, 0.07f + (i % 3) * 0.03f);
        }
        for (const auto& p : parts_) r3d::ballLo(p.p, 0.025f, ColorAlpha(p.color, (std::min)(1.f, p.life * 2.f)));
        drawAvatarShadow(body);
        r3d::endScene();
        aero::endKeepAlpha();

        // patlamalar: 3D konum ekrana cevrilip halka, parcacik ve ucan puan
        for (const auto& e : pending_) {
            Vector2 sp = fx::toScreen(e.p, cam);
            fx_.ring(sp, e.color, 80.f);
            fx_.burst(sp, e.color, 14, 360.f, 6.f);
            std::string t = "+" + std::to_string(e.pts);
            fx_.popup(sp, t, e.pts > 1 ? Color{ 255, 215, 80, 255 } : WHITE, e.pts > 1 ? 46.f : 38.f);
            if (e.combo >= 3) fx_.popup({ sp.x, sp.y - 54 }, "COMBO x" + std::to_string(e.combo), { 255, 140, 60, 255 }, 30.f, 1.0f);
        }
        pending_.clear();
        fx_.draw(c.fonts);

        // ---------------- arayuz ----------------
        int left = static_cast<int>(std::ceil(DURATION - time_));
        topBar(c, "", std::to_string((std::max)(left, 0)), T("Kaçan ", "Missed ") + std::to_string(missed_));
        {   // puan: her patlamada kisa bir "zipla"
            float k = 1.f + bump_ * 0.35f;
            std::string s = T("Puan ", "Score ") + std::to_string(score_);
            float sz = 34.f * k;
            text(c.fonts.bold, s, 28, 32 - sz / 2, sz, { 255, 215, 80, 255 });
        }
        // son 5 saniye: ortada buyuk, nabiz gibi atan geri sayim
        if (!over_ && present && left <= 5 && left > 0) {
            if (left != lastTick_) { lastTick_ = left; tickT_ = 1.f; }
            tickT_ = (std::max)(0.f, tickT_ - dt * 1.6f);
            float k = 1.f + tickT_ * 0.6f;
            textCenterShadow(c.fonts.bold, std::to_string(left), VW / 2.f, VH * 0.2f - 60 * k, 120 * k, ColorAlpha({ 255, 90, 80, 255 }, 0.35f + tickT_ * 0.6f));
        }
        if (!present && !over_) waitingForPlayer(c);
        else if (time_ < 3.f && !over_) textCenterShadow(c.fonts.light, T("Balonları ellerinle patlat!", "Pop the balloons with your hands!"), VW / 2.f, VH * 0.16f, 46, WHITE);
        if (over_) return resultScreen(c, T("Süre bitti!", "Time's up!"), score_, best_ ? *best_ : score_);
        return GameAction::None;
    }

private:
    struct Balloon { Vector3 p; float speed, wobble; Color color; };
    struct Part { Vector3 p, v; float life; Color color; };
    static constexpr float DURATION = 60.f, R = 0.16f;

    void spawnBalloon(float progress) {
        static const Color cols[] = { {240, 50, 80, 255}, {255, 205, 30, 255}, {80, 215, 70, 255}, {180, 80, 240, 255}, {20, 160, 255, 255}, {255, 120, 30, 255} };
        std::uniform_real_distribution<float> ux(-1.0f, 1.0f), uz(-0.15f, 0.15f), us(0.35f, 0.65f), uw(0, 6.28f);
        balloons_.push_back({ { px_ + ux(rng_), -0.3f, uz(rng_) }, us(rng_) * (1.f + progress * 0.9f), uw(rng_), cols[rng_() % 6] });
    }
    void burst(Vector3 p, Color col) {
        std::uniform_real_distribution<float> u(-1, 1);
        for (int i = 0; i < 14; ++i) parts_.push_back({ p, { u(rng_) * 1.6f, u(rng_) * 1.6f + 0.8f, u(rng_) * 1.2f }, 0.7f, col });
    }

    // Quaternius Nature Kit ile park: arkada agac halkasi, onde cali, cicek, cimen ve kayalar
    void buildPark(Vector3 eye) {
        (void)eye;
        park_.clear();
        std::mt19937 r(11);
        auto U = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
        const char* trees[] = { "CommonTree_1", "CommonTree_3", "CommonTree_5", "Pine_2", "Pine_5" };
        for (int i = 0; i < 16; ++i) {
            float x = -16.f + i * 2.1f + U(-0.6f, 0.6f), z = U(9.f, 15.f) + (i % 2) * 3.f;
            park_.add(trees[r() % 5], { x, 0, z }, U(0.48f, 0.62f), U(0, 6.28f));
        }
        for (float side : { -1.f, 1.f }) {   // yanlarda one dogru agaclar (cerceve)
            park_.add("CommonTree_1", { side * 6.5f, 0, 4.5f }, 0.6f, U(0, 6.28f));
            park_.add("Pine_5", { side * 8.5f, 0, 1.5f }, 0.55f, U(0, 6.28f));
        }
        const char* bushes[] = { "Bush_Common_Flowers", "Bush_Common_Flowers" };
        for (int i = 0; i < 12; ++i) {
            float x = U(-9.f, 9.f), z = U(5.f, 9.f);
            park_.add(bushes[r() % 2], { x, 0, z }, U(0.6f, 0.9f), U(0, 6.28f));
        }
        const char* small[] = { "Flower_3_Group", "Flower_4_Group", "Grass_Common_Short", "Grass_Wispy_Tall", "Clover_1", "Fern_1", "Plant_7_Big", "Mushroom_Common" };
        const float scl[] = { 0.28f, 0.25f, 0.3f, 0.28f, 0.3f, 0.35f, 0.5f, 0.5f };
        for (int i = 0; i < 60; ++i) {
            float x = U(-8.f, 8.f), z = U(-0.5f, 7.f);
            if (std::fabs(x) < 2.6f && z < 3.f) continue;   // oyuncunun alani ve balonlarin onu bos
            int k = static_cast<int>(r() % 8);
            park_.add(small[k], { x, 0, z }, scl[k] * U(0.8f, 1.2f), U(0, 6.28f));
        }
        park_.add("Rock_Medium_1", { -4.2f, 0, 3.6f }, 0.35f, 0.4f);
        park_.add("Rock_Medium_2", { 4.6f, 0, 4.2f }, 0.3f, 2.1f);
        park_.add("Rock_Medium_2", { 3.6f, 0, 6.8f }, 0.22f, 4.f);
        for (int i = 0; i < 10; ++i) park_.add("Pebble_Round_1", { U(-2.f, 2.f), 0, U(1.3f, 2.4f) }, U(0.5f, 0.9f), U(0, 6.28f));
    }
    void drawPark(float time) {
        for (float z = -6; z < 50; z += 4)   // parcali zemin: sis kose basina hesaplandigi icin
            for (float x = -40; x < 40; x += 8) r3d::ground(x, z, x + 8, z + 4, 0, { 120, 205, 70, 255 });
        r3d::outlineSuspended() = true;   // oyuncunun durdugu parlak yuvarlak cimen sahne
        r3d::draw(r3d::cylinder(), r3d::trs({ 0, -0.03f, 0 }, { 1.7f, 0.05f, 1.25f }), { 175, 235, 110, 255 }, 0.9f);
        r3d::outlineSuspended() = false;
        // uzak tepeler
        r3d::ellipsoid({ -12, -3.f, 30 }, { 18, 6.5f, 9 }, { 95, 190, 70, 255 });
        r3d::ellipsoid({ 12, -3.5f, 34 }, { 20, 7.5f, 10 }, { 85, 180, 65, 255 });
        if (r3d::hasTexModel("CommonTree_1")) park_.draw();
        // bulutlar
        for (int i = 0; i < 5; ++i) {
            float x = std::fmod(i * 11.f + time * 0.25f, 60.f) - 30.f;
            aero::cloud({ x, 9.f + (i % 3) * 1.6f, 34.f }, 1.3f + (i % 2) * 0.4f);
        }
    }

    r3d::Scenery park_;
    int* best_;
    std::vector<Balloon> balloons_;
    std::vector<Part> parts_;
    std::mt19937 rng_{ std::random_device{}() };
    struct PopEvt { Vector3 p; Color color; int pts, combo; };
    std::vector<PopEvt> pending_;
    fx::Layer fx_;
    int combo_ = 0, lastTick_ = -1;
    float comboT_ = 0, bump_ = 0, tickT_ = 0;
    float time_ = 0, spawn_ = 0, px_ = 0;
    int score_ = 0, missed_ = 0;
    bool over_ = false;
};
