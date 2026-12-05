// Kinext - Okculuk (3D): cicekli bir cayirda, tribunlerdeki seyircilerin onunde hedeflere ok at.
// Kontrol (webcam'e uygun, derinlik gerekmez):
//   - Yay eli: bir kolunu yana dogru uzat (yay).
//   - Ceken el: diger elini gogsune/omzuna getir ve biraz bekle -> yay gerilir (guc dolar).
//   - Nisan: gerili haldeyken yay elini yukari/asagi, ice/disa oynat; hedefteki nisangah hareket eder.
//   - Birakma: ceken eli omuzdan hizla uzaklastir (ya da indir) -> ok firlar.
// 3 seri x 4 ok; her seride hedef uzaklasir, ruzgar artar. Havadaki parlak balonlar +5 puan.
#pragma once
#include "games.hpp"
#include "avatar3d.hpp"
#include "aero.hpp"

class ArcheryGame : public Game {
public:
    explicit ArcheryGame(int* best) : best_(best) {}

    void reset() override {
        score_ = 0; arrowsLeft_ = ENDS * PER_END; end_ = 0; over_ = false;
        stuck_.clear(); flying_ = false; follow_ = 0; drawT_ = 0; drawn_ = false; msgTime_ = 0; cheer_ = 0;
        lastScores_.clear();
        setupEnd();
    }
    int score() const override { return score_; }
    bool finished() const override { return over_; }

    GameAction frame(GameContext& c) override {
        const float dt = c.dt;
        time_ += dt;
        msgTime_ = (std::max)(0.f, msgTime_ - dt);
        cheer_ = (std::max)(0.f, cheer_ - dt);
        const bool present = c.body.valid;

        Vector3 root = { 0, 0, 0 };
        // Yay eli: ekranda govdeden daha cok uzaklasan el (gerilmisken degismez).
        if (present && !drawn_) {
            const Skeleton& k = c.body;
            float cx = k[ShoulderCenter].x;
            bowRight_ = std::fabs(k[HandRight].x - cx) >= std::fabs(k[HandLeft].x - cx);
        }
        // Okcu yan durur: oyuncu kameraya donukken yana uzattigi kol dunyada hedefe (+z) bakar.
        // Ekranin sag yonu dunyada +z (yay sagda) ya da -z (yay solda) olur; maskot +x / -x yonune doner.
        Vector3 right = bowRight_ ? Vector3{ 0, 0, 1 } : Vector3{ 0, 0, -1 };
        Vector3 fwd = bowRight_ ? Vector3{ 1, 0, 0 } : Vector3{ -1, 0, 0 };
        Body3 body = present ? toWorld(c.body, root, right, fwd, 0.52f) : idleBody3(root, right, fwd, c.time, 0.52f);

        if (!over_ && present) updateControls(body, c.body, dt);
        updateArrow(dt);
        for (auto& b : balloons_) if (!b.popped) b.p.y = b.baseY + std::sin(time_ * 1.3f + b.phase) * 0.25f;
        for (auto& p : parts_) { p.p = Vector3Add(p.p, Vector3Scale(p.v, dt)); p.v.y -= 6.f * dt; p.life -= dt; }
        parts_.erase(std::remove_if(parts_.begin(), parts_.end(), [](const Part& p) { return p.life <= 0; }), parts_.end());

        // ---------------- kamera ----------------
        const float cs = bowRight_ ? 1.f : -1.f;   // kamera okcunun on-yan tarafinda: yuzu, yayi ve hedef birlikte gorunur
        Vector3 eyeHome = { 1.7f * cs, 2.05f, -3.4f }, tgtHome = { -0.25f * cs, 1.25f, targetZ_ * 0.55f };
        Vector3 eye = eyeHome, tgt = tgtHome;
        if (flying_ || follow_ > 0) {   // ok kamerasi: okun arkasindan gider, isabette hedefe yakin durur
            Vector3 a = arrow_.p;
            Vector3 back = Vector3Normalize(arrow_.v.z > 0.5f ? arrow_.v : Vector3{ 0, 0, 1 });
            Vector3 e = Vector3Subtract(a, Vector3Scale(back, 1.6f)); e.y += 0.35f; e.x -= 0.25f;
            e.z = (std::min)(e.z, targetZ_ - 2.2f);
            float k = std::clamp(arrowCamT_ / 0.25f, 0.f, 1.f);
            eye = Vector3Lerp(eyeHome, e, k);
            tgt = Vector3Lerp(tgtHome, flying_ ? Vector3Add(a, Vector3Scale(back, 3.f)) : Vector3{ target_.x, target_.y, targetZ_ }, k);
        }
        if (shake_ > 0) { shake_ -= dt; eye.x += std::sin(time_ * 80.f) * shake_ * 0.05f; eye.y += std::cos(time_ * 70.f) * shake_ * 0.05f; }
        camPos_ = eye;

        // ---------------- cizim ----------------
        aero::beginKeepAlpha();
        aero::sky(c.time, 1040.f, 100.f);
        Camera3D cam{ eye, tgt, { 0, 1, 0 }, 50.f, CAMERA_PERSPECTIVE };
        cam_ = cam;
        auto& L = r3d::light();
        L.eye = eye; L.sun = Vector3Normalize({ 0.4f, 1.f, -0.6f }); L.fill = Vector3Normalize({ -0.6f, 0.4f, 0.5f });
        L.ambient = 0.55f; L.sunK = 0.55f; L.fillK = 0.22f; L.specK = 0.6f; L.shininess = 28.f;
        L.fogColor = { 178, 228, 255, 255 }; L.fogStart = 30.f; L.fogEnd = 75.f;
        if (!meadow_.built()) {   // agir sahne: parca parca kurulur, bu sirada yukleme ekrani
            if (meadow_.empty()) buildMeadow();
            Color keepFog = L.fogColor;
            L.fogColor.a = 0;   // kamera hareket ettigi icin sissiz pisirilir
            float prog = meadow_.buildStep({ 0.f, 1.85f, -2.6f });
            L.fogColor = keepFog;
            if (!meadow_.built()) { aero::endKeepAlpha(); loadingScreen(c, prog, T("Okçuluk", "Archery")); return GameAction::None; }
        }

        r3d::beginScene(cam);
        drawField(c.time);
        drawCrowd();
        drawTarget();
        for (const auto& b : balloons_) if (!b.popped) aero::balloon(b.p, 0.22f, b.color, b.phase, c.time);
        for (const auto& s : stuck_) drawArrow(s.p, s.dir, 1.f);
        if (present || !over_) drawAvatar3D(body, c.avatar, c.accent, eye);
        drawBow(body, c);
        if (flying_) drawArrow(arrow_.p, Vector3Normalize(arrow_.v), 1.f);
        for (const auto& p : parts_) r3d::ballLo(p.p, 0.03f, ColorAlpha(p.color, (std::min)(1.f, p.life * 2.f)));
        drawAvatarShadow(body);
        r3d::endScene();
        aero::endKeepAlpha();

        // ---------------- arayuz ----------------
        drawHud(c);
        if (!present && !over_) waitingForPlayer(c);
        if (over_) return resultScreen(c, T("Atış bitti!", "Finished!"), score_, best_ ? *best_ : score_);
        return GameAction::None;
    }

private:
    static constexpr int ENDS = 3, PER_END = 4;
    static constexpr float TR = 0.62f;          // hedef yuzunun yaricapi (metre)
    static constexpr float G = 5.5f;            // oyun icin yumusatilmis yercekimi
    struct Arrow { Vector3 p, v; };
    struct Stuck { Vector3 p, dir; };
    struct Bal { Vector3 p; float baseY, phase; Color color; bool popped = false; };
    struct Part { Vector3 p, v; float life; Color color; };

    // --- seri kurulumu: hedef uzakligi, ruzgar, balonlar ---
    void setupEnd() {
        const float dists[] = { 12.f, 17.f, 22.f };
        targetZ_ = dists[(std::min)(end_, ENDS - 1)];
        target_ = { 0.f, 1.35f, targetZ_ };
        std::uniform_real_distribution<float> u(-1.f, 1.f);
        wind_ = end_ == 0 ? 0.f : u(rng_) * (end_ == 1 ? 1.6f : 3.f);
        balloons_.clear();
        static const Color cols[] = { { 240, 50, 80, 255 }, { 255, 205, 30, 255 }, { 80, 215, 70, 255 }, { 180, 80, 240, 255 }, { 20, 160, 255, 255 } };
        for (int i = 0; i < 2; ++i) {
            float side = i == 0 ? -1.f : 1.f;
            Bal b; b.p = { side * (1.6f + u(rng_) * 0.3f), 0, targetZ_ - 0.5f }; b.baseY = 2.1f + u(rng_) * 0.4f; b.phase = u(rng_) * 3.f; b.color = cols[rng_() % 5];
            b.p.y = b.baseY; balloons_.push_back(b);
        }
        stuck_.erase(std::remove_if(stuck_.begin(), stuck_.end(), [&](const Stuck& s) { return std::fabs(s.p.z - targetZ_) > 1.5f; }), stuck_.end());
    }

    // --- kontrol: yay eli, ceken el, germe, nisan, birakma ---
    void updateControls(const Body3& b, const Skeleton& sk, float dt) {
        if (flying_ || follow_ > 0) { drawn_ = false; drawT_ = 0; return; }
        float extL = Vector3Distance(b[HandLeft], b[ShoulderLeft]), extR = Vector3Distance(b[HandRight], b[ShoulderRight]);
        bool bowRight = bowRight_;
        Joint bowJ = bowRight ? HandRight : HandLeft, pullJ = bowRight ? HandLeft : HandRight;
        Joint pullSh = bowRight ? ShoulderLeft : ShoulderRight;
        float ext = bowRight ? extR : extL;
        float pullD = Vector3Distance(b[pullJ], b[pullSh]);
        float pullToHead = Vector3Distance(b[pullJ], b[Head]);
        bool armsUp = b[bowJ].y > b[Spine].y + 0.1f;
        bool anchored = (pullD < 0.3f || pullToHead < 0.3f) && b[pullJ].y > b[Spine].y;
        Vector3 pullV = Vector3Scale(Vector3Subtract(b[pullJ], lastPull_), 1.f / (std::max)(dt, 1e-3f));
        lastPull_ = b[pullJ];

        if (!drawn_) {
            if (armsUp && ext > 0.42f && anchored) {
                drawn_ = true; drawT_ = 0; aim_ = { 0, 0 };
                aim0_ = { sk[bowJ].x, sk[bowJ].y, sk[ShoulderCenter].x };
            }
            return;
        }
        drawT_ += dt;
        // nisan (kameradaki goruntuye gore, gerilmeye baslanan ana gore):
        //   yay elini yukari/asagi -> yukari/asagi; govdeni saga/sola kaydir -> saga/sola
        float dy = aim0_.y - sk[bowJ].y;              // goruntude y asagi dogru artar
        float dx = sk[ShoulderCenter].x - aim0_.z;    // aynali goruntu: ekranda saga = dunyada saga
        Vector2 want = { std::clamp(-dx * 4.f, -0.5f, 0.5f), std::clamp(dy * 4.f, -0.3f, 0.45f) };
        aim_.x += (want.x - aim_.x) * (std::min)(1.f, dt * 10.f);
        aim_.y += (want.y - aim_.y) * (std::min)(1.f, dt * 10.f);
        // cok uzun tutarsan kol yorulur: nisangah titrer
        float tired = std::clamp((drawT_ - 3.f) / 3.f, 0.f, 1.f);
        aimShake_ = { std::sin(time_ * 9.f) * 0.03f * tired, std::cos(time_ * 7.3f) * 0.03f * tired };

        bool released = drawT_ > 0.35f && (pullD > 0.42f && pullToHead > 0.42f || Vector3Length(pullV) > 2.2f);
        bool dropped = !armsUp || ext < 0.3f;
        if (released && !dropped) { shoot(); drawn_ = false; }
        else if (dropped) { drawn_ = false; drawT_ = 0; }
    }

    float power() const { return std::clamp(0.55f + drawT_ / 1.0f * 0.45f, 0.55f, 1.f); }

    // nisan acisindan ok yonu (yaw: saga +x, pitch: yukari)
    Vector3 aimDir() const {
        float yaw = aim_.x + aimShake_.x, pitch = aim_.y + aimShake_.y + 0.035f;
        return Vector3Normalize({ std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch) });
    }
    Vector3 launchPos() const { return { 0.f, 1.45f, 0.4f }; }

    void shoot() {
        arrow_.p = launchPos();
        arrow_.v = Vector3Scale(aimDir(), 30.f * power());
        flying_ = true; arrowCamT_ = 0; --arrowsLeft_;
    }

    // Bir sonraki atis icin nisan nereye dusecek: ucusu benzetip hedef duzlemindeki noktayi bulur
    Vector3 predictHit() const {
        Vector3 p = launchPos(), v = Vector3Scale(aimDir(), 30.f * power());
        for (int i = 0; i < 400 && p.z < targetZ_; ++i) {
            const float h = 0.01f;
            v.y -= G * h; v.x += wind_ * h;
            p = Vector3Add(p, Vector3Scale(v, h));
        }
        return p;
    }

    void updateArrow(float dt) {
        if (follow_ > 0) {
            arrowCamT_ += dt;
            follow_ -= dt;
            if (follow_ <= 0) nextArrow();
            return;
        }
        if (!flying_) return;
        arrowCamT_ += dt;
        Vector3 prev = arrow_.p;
        arrow_.v.y -= G * dt; arrow_.v.x += wind_ * dt;
        arrow_.p = Vector3Add(arrow_.p, Vector3Scale(arrow_.v, dt));
        // balonlar
        for (auto& b : balloons_) {
            if (b.popped) continue;
            if (segDist(prev, arrow_.p, b.p) < 0.26f) {
                b.popped = true; score_ += 5; lastScores_.push_back(5); burst(b.p, b.color, 22);
                say("+5", { 255, 215, 80, 255 }); cheer_ = 1.6f;
            }
        }
        // hedef duzlemi
        if (prev.z < targetZ_ - 0.05f && arrow_.p.z >= targetZ_ - 0.05f) {
            float k = (targetZ_ - 0.05f - prev.z) / (arrow_.p.z - prev.z);
            Vector3 hit = Vector3Lerp(prev, arrow_.p, k);
            float r = std::hypot(hit.x - target_.x, hit.y - target_.y);
            if (r < TR) {
                int pts = 10 - static_cast<int>(r / TR * 10.f);
                pts = std::clamp(pts, 1, 10);
                score_ += pts; lastScores_.push_back(pts);
                stuck_.push_back({ hit, Vector3Normalize(arrow_.v) });
                flying_ = false; follow_ = 1.5f; shake_ = pts >= 9 ? 0.5f : 0.25f;
                if (pts == 10) { say(T("TAM ORTA! 10", "BULLSEYE! 10"), { 255, 215, 80, 255 }); cheer_ = 2.2f; burst(hit, { 255, 225, 60, 255 }, 26); }
                else say(std::to_string(pts), pts >= 8 ? Color{ 255, 215, 80, 255 } : WHITE);
                if (pts >= 8) cheer_ = (std::max)(cheer_, 1.4f);
                return;
            }
        }
        if (arrow_.p.y <= 0.02f || arrow_.p.z > targetZ_ + 12.f) {   // iska: yere saplanir
            if (arrow_.p.y <= 0.02f) { arrow_.p.y = 0.02f; stuck_.push_back({ arrow_.p, Vector3Normalize(arrow_.v) }); }
            lastScores_.push_back(0);
            say(T("Iska!", "Miss!"), { 230, 230, 240, 255 });
            flying_ = false; follow_ = 1.1f;
        }
    }
    void nextArrow() {
        if (arrowsLeft_ <= 0) { over_ = true; if (best_ && score_ > *best_) *best_ = score_; return; }
        int done = ENDS * PER_END - arrowsLeft_;
        if (done % PER_END == 0) { ++end_; setupEnd(); say(T("Seri ", "End ") + std::to_string(end_ + 1) + " · " + std::to_string(static_cast<int>(targetZ_)) + " m", { 150, 225, 255, 255 }); }
    }

    static float segDist(Vector3 a, Vector3 b, Vector3 p) {
        Vector3 ab = Vector3Subtract(b, a);
        float t = std::clamp(Vector3DotProduct(Vector3Subtract(p, a), ab) / (std::max)(Vector3DotProduct(ab, ab), 1e-6f), 0.f, 1.f);
        return Vector3Distance(Vector3Add(a, Vector3Scale(ab, t)), p);
    }
    void burst(Vector3 p, Color col, int n) {
        std::uniform_real_distribution<float> u(-1, 1);
        for (int i = 0; i < n; ++i) parts_.push_back({ p, { u(rng_) * 1.8f, u(rng_) * 1.8f + 1.f, u(rng_) * 1.4f }, 0.8f, col });
    }
    void say(const std::string& m, Color col) { msg_ = m; msgColor_ = col; msgTime_ = 1.6f; }

    // --- cizim parcalari ---
    void buildMeadow() {
        meadow_.clear();
        std::mt19937 r(23);
        auto U = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
        const char* trees[] = { "CommonTree_1", "CommonTree_3", "CommonTree_5", "Pine_2", "Pine_5" };
        for (int i = 0; i < 18; ++i) meadow_.add(trees[r() % 5], { -18.f + i * 2.1f + U(-0.6f, 0.6f), 0, U(28.f, 34.f) }, U(0.5f, 0.7f), U(0, 6.28f));
        for (float side : { -1.f, 1.f })
            for (int i = 0; i < 4; ++i) meadow_.add(trees[r() % 5], { side * U(10.f, 13.f), 0, 6.f + i * 5.f + U(0, 2.f) }, U(0.5f, 0.65f), U(0, 6.28f));
        const char* small[] = { "Flower_3_Group", "Flower_4_Group", "Grass_Common_Short", "Grass_Wispy_Tall", "Clover_1", "Bush_Common_Flowers" };
        const float scl[] = { 0.26f, 0.24f, 0.28f, 0.26f, 0.28f, 0.6f };
        for (int i = 0; i < 70; ++i) {
            float x = U(-4.2f, 4.2f), z = U(3.f, 27.f);
            if (std::fabs(x) < 1.1f) continue;   // atis koridoru bos
            int k = static_cast<int>(r() % 6);
            meadow_.add(small[k], { x, 0, z }, scl[k] * U(0.8f, 1.2f), U(0, 6.28f));
        }
        for (int i = 0; i < 6; ++i) meadow_.add("Bush_Common_Flowers", { U(-6.f, 6.f), 0, U(24.f, 27.f) }, U(0.6f, 0.9f), U(0, 6.28f));
        meadow_.add("Rock_Medium_1", { -3.6f, 0, 9.f }, 0.3f, 0.5f);
        meadow_.add("Rock_Medium_2", { 3.8f, 0, 14.f }, 0.28f, 2.f);
    }
    void drawField(float time) {
        for (float z = -8; z < 60; z += 4)
            for (float x = -40; x < 40; x += 8) r3d::ground(x, z, x + 8, z + 4, -0.01f, { 120, 205, 70, 255 });
        // atis cizgisi ve koridor
        r3d::ground(-1.f, -1.f, 1.f, 1.f, 0.f, { 175, 235, 110, 255 }, 0.6f);
        r3d::flatQuad({ -1.2f, 0.004f, 0.75f }, { 1.2f, 0.004f, 0.75f }, { 1.2f, 0.004f, 0.85f }, { -1.2f, 0.004f, 0.85f }, { 255, 255, 255, 230 });
        for (float d : { 12.f, 17.f, 22.f }) {   // mesafe cizgileri
            r3d::flatQuad({ -1.1f, 0.004f, d - 1.f }, { 1.1f, 0.004f, d - 1.f }, { 1.1f, 0.004f, d - 0.94f }, { -1.1f, 0.004f, d - 0.94f }, { 255, 255, 255, 120 });
        }
        r3d::ellipsoid({ -16, -4.f, 48 }, { 22, 8, 10 }, { 95, 190, 70, 255 });
        r3d::ellipsoid({ 15, -4.5f, 52 }, { 24, 9, 10 }, { 85, 180, 65, 255 });
        for (int i = 0; i < 5; ++i) aero::cloud({ -30.f + i * 15.f + std::sin(i * 2.f) * 4.f + std::fmod(time * 0.3f, 15.f), 13.f + (i % 2) * 3.f, 60.f }, 2.f);
        if (r3d::hasTexModel("CommonTree_1")) meadow_.draw();
        // tribunler (iki yanda, parlak cam-beyaz basamaklar)
        r3d::outlineSuspended() = true;
        for (float sx : { -1.f, 1.f })
            for (int row = 0; row < 4; ++row) {
                Color st = row % 2 ? Color{ 200, 228, 248, 255 } : Color{ 225, 240, 252, 255 };
                r3d::cube({ sx * (5.4f + row * 0.9f), 0.2f + row * 0.4f, 9.f }, { 0.9f, 0.4f + row * 0.0f, 14.f }, st, 0, 0.6f);
            }
        for (float sx : { -1.f, 1.f })   // tribun onunde mavi parlak serit
            r3d::cube({ sx * 4.9f, 0.25f, 9.f }, { 0.1f, 0.5f, 14.f }, { 30, 160, 240, 255 }, 0, 1.2f);
        r3d::outlineSuspended() = false;
    }
    void drawCrowd() {
        if (!r3d::hasModel("crowd_body")) return;
        struct Fan { Vector3 p; float yaw, phase, size; Color col; std::vector<Color> cb, cl, cr; };
        static std::vector<Fan> fans;
        if (fans.empty()) {
            static const Color aero[] = { { 40, 200, 240, 255 }, { 120, 220, 70, 255 }, { 90, 160, 255, 255 }, { 225, 240, 252, 255 },
                                          { 20, 190, 175, 255 }, { 150, 140, 255, 255 }, { 255, 150, 200, 255 }, { 60, 230, 160, 255 } };
            std::mt19937 r(7);
            std::uniform_real_distribution<float> U(0.f, 1.f);
            for (int row = 0; row < 4; ++row)
                for (int s = -1; s <= 1; s += 2)
                    for (int i = 0; i < 14; ++i)
                        if (U(r) > 0.2f) fans.push_back({ { s * (5.4f + row * 0.9f), 0.4f + row * 0.4f, 2.5f + (i + 0.3f + 0.4f * U(r)) * 0.95f },
                                                          s < 0 ? 0.f : PI, U(r) * 6.28f, 0.95f + 0.2f * U(r), aero[r() % 8] });
        }
        const auto& bodyM = r3d::model("crowd_body");
        const auto& la = r3d::model("crowd_larm");
        const auto& ra = r3d::model("crowd_rarm");
        r3d::outlineSuspended() = true;
        const float t = time_, ex = std::clamp(cheer_ / 1.5f, 0.f, 1.f);
        const float tense = drawn_ ? std::clamp(drawT_ / 1.5f, 0.f, 1.f) : 0.f;   // yay gerilince seyirci nefesini tutar
        for (auto& f : fans) {
            float ph = t * (ex > 0 ? 9.f : 2.f) + f.phase;
            float hop = ex * std::fabs(std::sin(ph)) * 0.3f + (1 - ex) * (1 - tense) * 0.02f * std::sin(ph);
            float sway = (1 - ex) * (1 - tense) * 0.12f * std::sin(t * 1.3f + f.phase);
            float armUp = ex * (1.9f + 0.5f * std::sin(ph * 1.3f)) + (1 - ex) * 0.15f * (0.5f + 0.5f * std::sin(t * 0.9f + f.phase * 2.f));
            Matrix base = MatrixMultiply(MatrixMultiply(MatrixScale(f.size, f.size, f.size), MatrixRotateX(sway)),
                                         MatrixMultiply(MatrixRotateY(f.yaw), MatrixTranslate(f.p.x, f.p.y + hop, f.p.z)));
            if (f.cb.empty()) {
                Matrix rest = MatrixMultiply(MatrixScale(f.size, f.size, f.size), MatrixMultiply(MatrixRotateY(f.yaw), MatrixTranslate(f.p.x, f.p.y, f.p.z)));
                f.cb = r3d::bakeColors(bodyM, rest, f.col, 1.f); f.cl = r3d::bakeColors(la, rest, f.col, 1.f); f.cr = r3d::bakeColors(ra, rest, f.col, 1.f);
            }
            r3d::drawPrelit(bodyM, base, f.cb);
            for (int k = 0; k < 2; ++k) {
                float sz = k == 0 ? -0.17f : 0.17f, ang = (k == 0 ? 1.f : -1.f) * armUp;
                Matrix arm = MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -0.3f, -sz), MatrixRotateX(ang)), MatrixTranslate(0, 0.3f, sz));
                r3d::drawPrelit(k == 0 ? la : ra, MatrixMultiply(arm, base), k == 0 ? f.cl : f.cr);
            }
        }
        r3d::outlineSuspended() = false;
    }
    void drawTarget() {
        Vector3 c = target_;
        // ahsap sehpa
        Color wood = { 170, 115, 60, 255 };
        r3d::rod({ c.x - 0.55f, 0, c.z + 0.35f }, { c.x - 0.3f, c.y + 0.75f, c.z + 0.05f }, 0.035f, wood);
        r3d::rod({ c.x + 0.55f, 0, c.z + 0.35f }, { c.x + 0.3f, c.y + 0.75f, c.z + 0.05f }, 0.035f, wood);
        r3d::rod({ c.x, 0, c.z + 0.9f }, { c.x, c.y + 0.6f, c.z + 0.1f }, 0.035f, wood);
        // saman govde ve parlak halkalar (disaridan iceri: beyaz, siyah, mavi, kirmizi, sari)
        Matrix face = MatrixRotateX(PI / 2);
        r3d::draw(r3d::cylinder(), r3d::trs({ c.x, c.y, c.z + 0.1f }, { TR + 0.08f, 0.2f, TR + 0.08f }, face), { 230, 200, 120, 255 }, 0.2f);
        const Color rings[] = { { 248, 248, 250, 255 }, { 40, 44, 56, 255 }, { 30, 150, 240, 255 }, { 235, 50, 60, 255 }, { 255, 210, 40, 255 } };
        for (int i = 0; i < 5; ++i) {
            float rr = TR * (1.f - i * 0.2f);
            r3d::draw(r3d::cylinder(), r3d::trs({ c.x, c.y, c.z - 0.01f - i * 0.004f }, { rr, 0.01f, rr }, face), rings[i], 1.4f);
        }
        r3d::draw(r3d::cylinder(), r3d::trs({ c.x, c.y, c.z - 0.035f }, { TR * 0.06f, 0.01f, TR * 0.06f }, face), { 255, 250, 200, 255 }, 1.4f);
        r3d::shadow({ c.x, 0, c.z + 0.3f }, 0.8f, 0.3f);
    }
    // ok: govde, uc ve renkli tuyler
    void drawArrow(Vector3 tip, Vector3 dir, float s) {
        Vector3 tail = Vector3Subtract(tip, Vector3Scale(dir, 0.75f * s));
        Vector3 neck = Vector3Subtract(tip, Vector3Scale(dir, 0.07f * s));
        r3d::rod(tail, neck, 0.008f, { 235, 225, 205, 255 });
        r3d::limb(neck, tip, 0.016f, 0.001f, { 190, 200, 215, 255 }, 1.5f);
        Vector3 side = Vector3Normalize(Vector3CrossProduct(dir, { 0, 1, 0 }));
        if (Vector3Length(side) < 0.1f) side = { 1, 0, 0 };
        Vector3 up = Vector3CrossProduct(side, dir);
        for (int k = 0; k < 3; ++k) {
            float a = k * 2.094f;
            Vector3 off = Vector3Add(Vector3Scale(side, std::cos(a) * 0.03f), Vector3Scale(up, std::sin(a) * 0.03f));
            Vector3 f0 = Vector3Add(tail, Vector3Scale(dir, 0.02f)), f1 = Vector3Add(tail, Vector3Scale(dir, 0.14f));
            r3d::flatQuad(f0, f1, Vector3Add(f1, Vector3Scale(off, 0.4f)), Vector3Add(f0, off), k == 0 ? Color{ 255, 70, 120, 255 } : Color{ 40, 190, 240, 255 });
        }
    }
    // yay: yay elinde dikey kavisli govde; gerilince kiris ceken ele gider ve ok yerinde durur
    void drawBow(const Body3& b, GameContext& c) {
        Joint bowJ = bowRight_ ? HandRight : HandLeft, pullJ = bowRight_ ? HandLeft : HandRight;
        Vector3 grip, fore; avatarHand(b, c.avatar, bowJ, grip, fore);
        Vector3 pullP, pf; avatarHand(b, c.avatar, pullJ, pullP, pf);
        Vector3 fwd = { 0, 0, 1 };
        float bend = drawn_ ? 0.1f + 0.08f * (power() - 0.55f) / 0.45f : 0.1f;
        const int N = 8;
        Vector3 prev{};
        Vector3 topTip{}, botTip{};
        for (int i = 0; i <= N; ++i) {
            float t = i / static_cast<float>(N) * 2.f - 1.f;   // -1 alt, 1 ust
            Vector3 p = { grip.x, grip.y + t * 0.62f, grip.z + bend * (1.f - t * t) * 1.f };
            p = Vector3Add(p, Vector3Scale(fwd, 0.02f));
            if (i > 0) r3d::limb(prev, p, i == N / 2 || i == N / 2 + 1 ? 0.03f : 0.022f, 0.018f, { 40, 70, 120, 255 }, 1.4f);
            if (i == 0) botTip = p;
            if (i == N) topTip = p;
            prev = p;
        }
        r3d::ball(grip, 0.034f, { 30, 170, 240, 255 }, 1.6f);   // parlak tutamak
        Vector3 nock = drawn_ ? pullP : Vector3{ grip.x, grip.y, grip.z + bend * 0.2f };
        DrawLine3D(topTip, nock, { 245, 245, 255, 255 });
        DrawLine3D(nock, botTip, { 245, 245, 255, 255 });
        if (drawn_) {
            Vector3 dir = Vector3Normalize(Vector3Subtract(Vector3Add(grip, Vector3Scale(aimDir(), 0.3f)), nock));
            drawArrow(Vector3Add(nock, Vector3Scale(dir, 0.78f)), dir, 1.f);
        }
    }
    void drawHud(GameContext& c) {
        // ust bilgi: puan, seri ve kalan oklar, ruzgar
        DrawRectangle(0, 0, VW, 64, { 0, 0, 0, 120 });
        text(c.fonts.bold, T("Puan ", "Score ") + std::to_string(score_), 24, 14, 34, { 255, 215, 80, 255 });
        textCenter(c.fonts.regular, T("Seri ", "End ") + std::to_string((std::min)(end_ + 1, ENDS)) + "/" + std::to_string(ENDS) + "  ·  " + std::to_string(static_cast<int>(targetZ_)) + " m", VW / 2.f, 18, 28, WHITE);
        for (int i = 0; i < arrowsLeft_; ++i) {   // kalan oklar
            float x = VW - 40.f - i * 18.f;
            DrawRectangleRec({ x, 16, 4, 34 }, { 235, 225, 205, 255 });
            DrawTriangle({ x - 4, 20 }, { x + 8, 20 }, { x + 2, 10 }, { 190, 200, 215, 255 });
            DrawRectangleRec({ x - 3, 42, 10, 8 }, { 255, 70, 120, 255 });
        }
        // ruzgar gostergesi
        float wx = VW - 210.f;
        textCenter(c.fonts.regular, T("Rüzgar", "Wind"), wx, 72, 22, { 230, 240, 250, 255 });
        if (std::fabs(wind_) < 0.05f) textCenter(c.fonts.regular, "—", wx, 96, 26, WHITE);
        else {
            float len = 20.f + std::fabs(wind_) * 18.f, sgn = wind_ > 0 ? -1.f : 1.f;   // dunya +x ekranda sola
            DrawLineEx({ wx - len / 2 * sgn, 112 }, { wx + len / 2 * sgn, 112 }, 5, { 120, 220, 255, 255 });
            DrawTriangle({ wx + len / 2 * sgn + 12 * sgn, 112 }, { wx + len / 2 * sgn, sgn > 0 ? 102.f : 122.f }, { wx + len / 2 * sgn, sgn > 0 ? 122.f : 102.f }, { 120, 220, 255, 255 });
        }
        // nisangah: gerili haldeyken okun hedef duzleminde duşecegi yer
        if (drawn_ && !flying_) {
            Vector3 h = predictHit();
            Vector2 s = GetWorldToScreenEx(h, cam_, VW, VH);
            float rad = 16.f + (1.f - (power() - 0.55f) / 0.45f) * 14.f;
            DrawRing(s, rad - 3, rad, 0, 360, 32, { 255, 255, 255, 230 });
            DrawCircleV(s, 4, { 255, 70, 120, 255 });
            // guc cubugu
            float pw = (power() - 0.55f) / 0.45f;
            DrawRectangleRounded({ VW / 2.f - 160, VH - 70.f, 320, 18 }, 1.f, 8, { 0, 0, 0, 130 });
            DrawRectangleRounded({ VW / 2.f - 160, VH - 70.f, 320 * pw, 18 }, 1.f, 8, pw >= 0.99f ? Color{ 255, 215, 80, 255 } : Color{ 120, 220, 255, 255 });
        }
        // son atislarin puanlari
        float y = VH - 120.f;
        for (size_t i = 0; i < lastScores_.size(); ++i) {
            int v = lastScores_[i];
            float x = 30.f + (i % 12) * 44.f;
            Color bg = v >= 9 ? Color{ 255, 210, 40, 230 } : v >= 7 ? Color{ 235, 50, 60, 230 } : v >= 5 ? Color{ 30, 150, 240, 230 } : v >= 3 ? Color{ 40, 44, 56, 230 } : Color{ 240, 240, 245, 230 };
            DrawCircleV({ x, y }, 18, bg);
            textCenter(c.fonts.bold, std::to_string(v), x, y - 14, 24, v >= 9 || v <= 2 ? Color{ 30, 30, 40, 255 } : WHITE);
        }
        if (msgTime_ > 0) {
            float a = (std::min)(1.f, msgTime_ * 3.f), pop = 1.f + (std::max)(0.f, msgTime_ - 1.3f) * 1.5f;
            textCenterShadow(c.fonts.bold, msg_, VW / 2.f, VH * 0.3f, 80 * pop, ColorAlpha(msgColor_, a));
        }
        if (!over_ && !drawn_ && !flying_ && follow_ <= 0 && c.body.valid && stuck_.size() < 2 && end_ == 0)
            textCenterShadow(c.fonts.regular, T("Bir kolunu yana uzat, diğer elini göğsüne çek, bekle ve bırak!", "Stretch one arm out, pull the other hand to your chest, hold and release!"),
                             VW / 2.f, VH - 60.f, 30, WHITE);
    }

    int* best_ = nullptr;
    int score_ = 0, arrowsLeft_ = ENDS * PER_END, end_ = 0;
    bool over_ = false, flying_ = false, drawn_ = false, bowRight_ = true;
    float time_ = 0, drawT_ = 0, follow_ = 0, arrowCamT_ = 0, shake_ = 0, msgTime_ = 0, cheer_ = 0;
    float targetZ_ = 12.f, wind_ = 0;
    Vector3 target_{}, aim0_{}, lastPull_{}, camPos_{};
    Vector2 aim_{}, aimShake_{};
    Arrow arrow_{};
    std::vector<Stuck> stuck_;
    std::vector<Bal> balloons_;
    std::vector<Part> parts_;
    std::vector<int> lastScores_;
    std::string msg_;
    Color msgColor_ = WHITE;
    Camera3D cam_{};
    r3d::Scenery meadow_;
    std::mt19937 rng_{ std::random_device{}() };
};
