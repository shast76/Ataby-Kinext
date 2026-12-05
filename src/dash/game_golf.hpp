// Kinext - Golf (3D): Frutiger Aero bir sahada, seyirciler onunde 3 delik.
// Kontrol (webcam'e uygun):
//   - Hazirlan: ellerini birlestir ve bel hizasinda tut (sopayi tutar gibi). Kisa bir sure bekle.
//   - Nisan: bu sirada govdeni saga/sola kaydirarak yonu ayarla (ok isareti doner).
//   - Vurus: birlesik ellerini omzunun ustune kaldir (ne kadar yuksek, o kadar guclu), sonra hizla asagi indir.
//   - Yesilde (deligin yakininda) ayni hareket kisa bir "putt" olur; guc ihtiyaca gore otomatik olceklenir.
// Puan: her delik icin (par + 3 - vurus) x 100.
#pragma once
#include "games.hpp"
#include "avatar3d.hpp"
#include "aero.hpp"

class GolfGame : public Game {
public:
    explicit GolfGame(int* best) : best_(best) {}

    void reset() override {
        hole_ = 0; score_ = 0; over_ = false; strokesTotal_ = 0; holeScores_.clear();
        startHole();
    }
    int score() const override { return score_; }
    bool finished() const override { return over_; }

    GameAction frame(GameContext& c) override {
        const float dt = c.dt;
        time_ += dt; stateT_ += dt;
        msgTime_ = (std::max)(0.f, msgTime_ - dt);
        cheer_ = (std::max)(0.f, cheer_ - dt);
        const bool present = c.body.valid;

        // Atis yonu (pine dogru + nisan sapmasi)
        Vector3 toPin = Vector3Subtract(pin_, ball_.p); toPin.y = 0;
        float baseYaw = std::atan2(toPin.x, toPin.z);
        float yaw = baseYaw + aimYaw_;
        Vector3 d = { std::sin(yaw), 0, std::cos(yaw) };
        Vector3 side = { d.z, 0, -d.x };   // d'nin sagi (yukaridan bakinca)
        // Golfcu yan durur: ekranda saga kaldirilan eller (backswing) hedefin tersine gider.
        Vector3 bodyRight = Vector3Negate(d), bodyFwd = Vector3Negate(side);   // yuzu topa (-side tarafindan)
        Vector3 root = Vector3Add(ball_.p, Vector3Scale(side, 0.55f)); root.y = 0;
        if (state_ == State::Flying || state_ == State::Rolling) root = golferSpot_;
        else golferSpot_ = root;
        Body3 body = present ? toWorld(c.body, root, bodyRight, bodyFwd, 0.52f) : idleBody3(root, bodyRight, bodyFwd, c.time, 0.52f);

        if (nextHoleT_ > 0) {   // delik bitti: kisa kutlama, sonra siradaki delik
            nextHoleT_ -= dt;
            if (nextHoleT_ <= 0) {
                if (++hole_ >= HOLES) { over_ = true; if (best_ && score_ > *best_) *best_ = score_; }
                else startHole();
            }
        }
        if (!over_ && present) updateSwing(c.body, dt);
        gripHands(body);
        updateBall(dt);

        // ---------------- kamera ----------------
        Vector3 eye, tgt;
        if (state_ == State::Flying || state_ == State::Rolling || state_ == State::Holed) {
            Vector3 v = ball_.v; v.y = 0;
            Vector3 dir = Vector3Length(v) > 0.5f ? Vector3Normalize(v) : flyDir_;
            flyDir_ = dir;
            float back = onGreen_ ? 3.f : 9.f, up = onGreen_ ? 1.6f : 4.f;
            Vector3 want = Vector3Add(Vector3Subtract(ball_.p, Vector3Scale(dir, back)), { 0, up, 0 });
            want.y = (std::max)(want.y, ball_.p.y * 0.6f + up);
            camEye_ = Vector3Lerp(camEye_, want, (std::min)(1.f, dt * 4.f));
            eye = camEye_; tgt = Vector3Add(ball_.p, Vector3Scale(dir, 2.f));
        } else {
            // golfcunun tamami, topu ve sopasi gorunsun: arkadan-yandan, biraz yukaridan
            float back = onGreen_ ? 3.2f : 4.4f;
            eye = Vector3Add(Vector3Subtract(ball_.p, Vector3Scale(d, back)), Vector3Add(Vector3Scale(side, onGreen_ ? 1.6f : 2.2f), { 0, onGreen_ ? 1.6f : 1.9f, 0 }));
            tgt = Vector3Add(ball_.p, Vector3Add(Vector3Add(Vector3Scale(d, onGreen_ ? 6.f : 26.f), Vector3Scale(side, 0.3f)), { 0, onGreen_ ? 0.f : 1.2f, 0 }));
            camEye_ = eye;
        }
        if (shake_ > 0) { shake_ -= dt; eye.y += std::sin(time_ * 70.f) * shake_ * 0.04f; }

        // ---------------- cizim ----------------
        aero::beginKeepAlpha();
        aero::sky(c.time, 1060.f, 95.f);
        Camera3D cam{ eye, tgt, { 0, 1, 0 }, 52.f, CAMERA_PERSPECTIVE };
        auto& L = r3d::light();
        L.eye = eye; L.sun = Vector3Normalize({ 0.4f, 1.f, -0.5f }); L.fill = Vector3Normalize({ -0.6f, 0.4f, 0.5f });
        L.ambient = 0.56f; L.sunK = 0.55f; L.fillK = 0.22f; L.specK = 0.6f; L.shininess = 28.f;
        L.fogColor = { 178, 228, 255, 255 }; L.fogStart = 80.f; L.fogEnd = 300.f;
        if (!course_.built()) {   // agir sahne: parca parca kurulur, bu sirada yukleme ekrani
            if (course_.empty()) buildCourse();
            Color keepFog = L.fogColor;
            L.fogColor.a = 0;   // kamera hareket ettigi icin sissiz pisirilir
            float prog = course_.buildStep({ 0, 2.f, -4.f });
            L.fogColor = keepFog;
            if (!course_.built()) { aero::endKeepAlpha(); loadingScreen(c, prog, "Golf"); return GameAction::None; }
        }

        r3d::beginScene(cam);
        drawCourse(c.time);
        drawCrowd();
        drawPin();
        bool showGolfer = state_ != State::Flying && state_ != State::Rolling && state_ != State::Holed ? true : Vector3Distance(eye, root) < 30.f;
        if (showGolfer) {
            drawAvatar3D(body, c.avatar, c.accent, eye);
            drawClub(body, c);
            drawAvatarShadow(body);
        }
        if (state_ != State::Holed) {
            r3d::ball(Vector3Add(ball_.p, { 0, BALL_R, 0 }), BALL_R * (state_ == State::Flying ? 1.6f : 1.f), WHITE, 1.2f);
            r3d::shadow({ ball_.p.x, 0, ball_.p.z }, 0.05f, 0.35f, 0.005f);
        }
        if (state_ == State::Ready || state_ == State::Backswing) drawAimArrow(d);
        for (const auto& p : parts_) r3d::ballLo(p.p, 0.05f, ColorAlpha(p.color, (std::min)(1.f, p.life * 2.f)));
        r3d::endScene();
        aero::endKeepAlpha();
        for (auto& p : parts_) { p.p = Vector3Add(p.p, Vector3Scale(p.v, dt)); p.v.y -= 6.f * dt; p.life -= dt; }
        parts_.erase(std::remove_if(parts_.begin(), parts_.end(), [](const Part& p) { return p.life <= 0; }), parts_.end());

        drawHud(c);
        if (!present && !over_) waitingForPlayer(c);
        if (over_) return resultScreen(c, T("Tur bitti!", "Round over!"), score_, best_ ? *best_ : score_);
        return GameAction::None;
    }

private:
    enum class State { Address, Ready, Backswing, Flying, Rolling, Holed };
    struct Ball { Vector3 p{}, v{}; };
    struct Part { Vector3 p, v; float life; Color color; };
    struct Hole { float len, bend, par; bool water; };
    static constexpr float BALL_R = 0.06f, HOLE_R = 0.12f, GREEN_R = 12.f;
    static constexpr int HOLES = 3, MAX_STROKES = 7;

    const Hole& hole() const {
        static const Hole holes[HOLES] = { { 110.f, 8.f, 3.f, false }, { 150.f, -14.f, 4.f, true }, { 85.f, 4.f, 3.f, false } };
        return holes[(std::min)(hole_, HOLES - 1)];
    }
    // Golf tutusu: iki el sopanin sapinda ust uste (sol el ustte). Iskeletteki eller biraz ayrik olsa da
    // maskotun elleri birlesik cizilir; dirsekler de buna gore hafifce iceri alinir.
    static void gripHands(Body3& b) {
        Vector3 mid = Vector3Scale(Vector3Add(b.j[HandLeft], b.j[HandRight]), 0.5f);
        Vector3 sc = Vector3Scale(Vector3Add(b.j[ShoulderLeft], b.j[ShoulderRight]), 0.5f);
        Vector3 down = Vector3Subtract(mid, sc);
        float L = Vector3Length(down);
        Vector3 dn = L > 1e-3f ? Vector3Scale(down, 1.f / L) : Vector3{ 0, -1, 0 };
        b.j[HandLeft] = Vector3Subtract(mid, Vector3Scale(dn, 0.035f));
        b.j[HandRight] = Vector3Add(mid, Vector3Scale(dn, 0.035f));
        b.j[WristLeft] = Vector3Lerp(b.j[WristLeft], Vector3Subtract(b.j[HandLeft], Vector3Scale(dn, 0.06f)), 0.8f);
        b.j[WristRight] = Vector3Lerp(b.j[WristRight], Vector3Subtract(b.j[HandRight], Vector3Scale(dn, 0.06f)), 0.8f);
        for (Joint e : { ElbowLeft, ElbowRight }) {
            Joint sh = e == ElbowLeft ? ShoulderLeft : ShoulderRight;
            Vector3 want = Vector3Lerp(b.j[sh], mid, 0.5f);
            b.j[e] = Vector3Lerp(b.j[e], want, 0.5f);
        }
    }
    void startHole() {
        const Hole& h = hole();
        pin_ = { h.bend, 0, h.len };
        ball_ = {}; ball_.p = { 0, 0, 0 };
        lastSafe_ = ball_.p;
        strokes_ = 0; aimYaw_ = 0; onGreen_ = false;
        state_ = State::Address; stateT_ = 0;
        course_.clear();
        say(T("Delik ", "Hole ") + std::to_string(hole_ + 1) + " · Par " + std::to_string(static_cast<int>(h.par)) + " · " + std::to_string(static_cast<int>(h.len)) + " m",
            { 150, 225, 255, 255 });
    }
    void finishHole(bool holed) {
        int pts = (std::max)(0, static_cast<int>(hole().par) + 3 - strokes_) * 100;
        if (!holed) pts = 0;
        score_ += pts; strokesTotal_ += strokes_; holeScores_.push_back(strokes_);
        nextHoleT_ = 2.6f;
    }

    // --- vurus hareketi: eller birlesik, bel -> omuz ustu (backswing) -> hizla asagi ---
    void updateSwing(const Skeleton& sk, float dt) {
        if (nextHoleT_ > 0) return;
        if (state_ == State::Flying || state_ == State::Rolling || state_ == State::Holed) return;
        Vector2 hl = { sk[HandLeft].x, sk[HandLeft].y }, hr = { sk[HandRight].x, sk[HandRight].y };
        Vector2 hm = { (hl.x + hr.x) / 2, (hl.y + hr.y) / 2 };
        float torso = std::fabs(sk[HipCenter].y - sk[ShoulderCenter].y) + 1e-3f;
        bool together = Vector2Distance(hl, hr) < torso * 0.55f;
        float lift = (sk[HipCenter].y - hm.y) / torso;   // 0: kalca, 1: omuz, ~1.5: bas ustu

        // Hizli hareketlerde takip birkac kare geride kalabilir: esikler genis, vurus "iniste dusus" ile algilanir.
        liftHist_[histI_ = (histI_ + 1) % 12] = lift;
        float recentMax = 0;
        for (float v : liftHist_) recentMax = (std::max)(recentMax, v);   // son ~0.4 sn
        switch (state_) {
        case State::Address:
            if ((together || Vector2Distance(hl, hr) < torso * 0.9f) && lift < 0.6f) {
                readyT_ += dt;
                if (readyT_ > 0.3f) { state_ = State::Ready; stateT_ = 0; aim0_ = sk[ShoulderCenter].x; }
            } else readyT_ = 0;
            break;
        case State::Ready: {
            // nisan: govdeyi saga/sola kaydir (sadece eller asagidayken)
            if (lift < 0.5f) {
                float dx = sk[ShoulderCenter].x - aim0_;
                float want = std::clamp(-dx * 3.f, -0.35f, 0.35f);
                aimYaw_ += (want - aimYaw_) * (std::min)(1.f, dt * 6.f);
            }
            if (lift > 0.5f) { state_ = State::Backswing; stateT_ = 0; maxLift_ = lift; }
            break;
        }
        case State::Backswing:
            maxLift_ = (std::max)(maxLift_, lift);
            // vurus: eller tepeden hizla dustu (son 0.4 sn'deki en yuksek noktadan en az 0.45 asagi)
            if (maxLift_ > 0.55f && (recentMax - lift > 0.45f || lift < 0.3f)) {
                float speedK = stateT_ < 2.5f ? 1.f : 0.8f;
                swing(std::clamp((maxLift_ - 0.4f) / 0.8f, 0.15f, 1.f) * speedK);
            } else if (stateT_ > 5.f) { state_ = State::Address; readyT_ = 0; }
            break;
        default: break;
        }
    }
    void swing(float power) {
        ++strokes_;
        lastSafe_ = ball_.p;
        Vector3 toPin = Vector3Subtract(pin_, ball_.p); toPin.y = 0;
        float yaw = std::atan2(toPin.x, toPin.z) + aimYaw_;
        Vector3 d = { std::sin(yaw), 0, std::cos(yaw) };
        if (onGreen_) {   // putt: deligin uzakligina gore olceklenmis yuvarlanma
            float dist = Vector3Length(toPin);
            float v = std::sqrt(2.f * GREEN_DEC * dist) * (0.55f + power * 0.75f);
            ball_.v = Vector3Scale(d, v);
            state_ = State::Rolling;
        } else {
            float v = 20.f + 30.f * power;
            float ang = 14.f * DEG2RAD + (1.f - power) * 6.f * DEG2RAD;
            ball_.v = { d.x * v * std::cos(ang), v * std::sin(ang), d.z * v * std::cos(ang) };
            state_ = State::Flying;
            shake_ = 0.2f + power * 0.3f;
        }
        stateT_ = 0; flyDir_ = d; aimYaw_ = 0;
        burst(Vector3Add(ball_.p, { 0, 0.1f, 0 }), WHITE, 10);
    }

    // --- top fizigi: ucus, sekme, yuvarlanma, kum, su, delik ---
    static constexpr float GREEN_DEC = 1.6f;
    enum class Surf { Fairway, Rough, Green, Sand, Water };
    Surf surface(Vector3 p) const {
        if (Vector2Distance({ p.x, p.z }, { pin_.x, pin_.z }) < GREEN_R) return Surf::Green;
        const Hole& h = hole();
        if (h.water) { Vector3 w = waterPos(); if (std::hypot((p.x - w.x) / 9.f, (p.z - w.z) / 5.f) < 1.f) return Surf::Water; }
        Vector3 b = bunkerPos(); if (std::hypot((p.x - b.x) / 4.f, (p.z - b.z) / 2.5f) < 1.f) return Surf::Sand;
        // fairway: tee->pin seridi, 22 m genis
        Vector3 a = { 0, 0, 0 }, e = pin_;
        Vector3 ab = Vector3Subtract(e, a);
        float t = std::clamp(Vector3DotProduct(Vector3Subtract(p, a), ab) / Vector3DotProduct(ab, ab), 0.f, 1.f);
        Vector3 q = Vector3Add(a, Vector3Scale(ab, t));
        return Vector2Distance({ p.x, p.z }, { q.x, q.z }) < 11.f ? Surf::Fairway : Surf::Rough;
    }
    Vector3 bunkerPos() const { return { pin_.x + (hole().bend > 0 ? -9.f : 9.f), 0, pin_.z - 7.f }; }
    Vector3 waterPos() const { return { pin_.x * 0.6f + 2.f, 0, pin_.z * 0.62f }; }

    void updateBall(float dt) {
        if (state_ == State::Flying) {
            ball_.v.y -= 9.8f * dt;
            ball_.p = Vector3Add(ball_.p, Vector3Scale(ball_.v, dt));
            if (ball_.p.y <= 0) {
                ball_.p.y = 0;
                Surf s = surface(ball_.p);
                if (s == Surf::Water) { splash(); return; }
                if (s == Surf::Sand) { ball_.v = {}; endShot(); return; }
                float keep = s == Surf::Green ? 0.55f : s == Surf::Fairway ? 0.5f : 0.3f;
                ball_.v.y = -ball_.v.y * 0.32f; ball_.v.x *= keep; ball_.v.z *= keep;
                if (ball_.v.y < 1.2f) { ball_.v.y = 0; state_ = State::Rolling; }
            }
            return;
        }
        if (state_ == State::Rolling) {
            Surf s = surface(ball_.p);
            if (s == Surf::Water) { splash(); return; }
            float dec = s == Surf::Green ? GREEN_DEC : s == Surf::Fairway ? 4.f : s == Surf::Sand ? 30.f : 9.f;
            float sp = Vector3Length(ball_.v);
            Vector3 prev = ball_.p;
            ball_.p = Vector3Add(ball_.p, Vector3Scale(ball_.v, dt));
            // delik: yeterince yavas gecerse duser
            Vector3 pc = { pin_.x, 0, pin_.z };
            Vector3 ab = Vector3Subtract(ball_.p, prev);
            float t = std::clamp(Vector3DotProduct(Vector3Subtract(pc, prev), ab) / (std::max)(Vector3DotProduct(ab, ab), 1e-6f), 0.f, 1.f);
            float dmin = Vector3Distance(Vector3Add(prev, Vector3Scale(ab, t)), pc);
            if (dmin < HOLE_R && sp < 5.f) { holed(); return; }
            float nsp = (std::max)(0.f, sp - dec * dt);
            ball_.v = sp > 1e-4f ? Vector3Scale(ball_.v, nsp / sp) : Vector3{};
            if (nsp <= 0.02f) endShot();
        }
        if (state_ == State::Holed) {
            ball_.p.y -= dt * 0.5f;
        }
    }
    void endShot() {
        state_ = State::Address; stateT_ = 0; readyT_ = 0; ball_.v = {};
        onGreen_ = surface(ball_.p) == Surf::Green;
        float dist = Vector2Distance({ ball_.p.x, ball_.p.z }, { pin_.x, pin_.z });
        if (strokes_ >= MAX_STROKES) { say(T("Top alindi", "Picked up"), { 230, 230, 240, 255 }); state_ = State::Holed; finishHole(false); return; }
        say(onGreen_ ? T("Yeşilde! ", "On the green! ") + fmt1(dist) + " m" : fmt1(dist) + T(" m kaldı", " m to go"), onGreen_ ? Color{ 120, 230, 120, 255 } : WHITE);
        if (onGreen_) cheer_ = 1.2f;
    }
    void splash() {
        burst(Vector3Add(ball_.p, { 0, 0.1f, 0 }), { 120, 210, 255, 255 }, 26);
        say(T("Suya düştü! +1", "In the water! +1"), { 120, 210, 255, 255 });
        ++strokes_;
        ball_.p = lastSafe_; ball_.v = {};
        state_ = State::Address; stateT_ = 0; readyT_ = 0;
        onGreen_ = surface(ball_.p) == Surf::Green;
    }
    void holed() {
        state_ = State::Holed; stateT_ = 0; ball_.v = {};
        ball_.p = { pin_.x, 0, pin_.z };
        int par = static_cast<int>(hole().par), diff = strokes_ - par;
        std::string name = strokes_ == 1 ? T("DELİKTE TEK VURUŞ!", "HOLE IN ONE!") : diff <= -2 ? "EAGLE!" : diff == -1 ? "BIRDIE!" : diff == 0 ? "PAR" : diff == 1 ? "BOGEY" : "+" + std::to_string(diff);
        say(name, diff <= 0 ? Color{ 255, 215, 80, 255 } : WHITE);
        cheer_ = diff <= 0 ? 2.5f : 1.2f;
        burst({ pin_.x, 0.3f, pin_.z }, { 255, 225, 60, 255 }, 30);
        finishHole(true);
    }
    static std::string fmt1(float v) { char b[16]; std::snprintf(b, sizeof(b), "%.0f", v); return b; }
    void burst(Vector3 p, Color col, int n) {
        std::uniform_real_distribution<float> u(-1, 1);
        for (int i = 0; i < n; ++i) parts_.push_back({ p, { u(rng_) * 2.f, u(rng_) * 1.5f + 2.f, u(rng_) * 2.f }, 0.9f, col });
    }
    void say(const std::string& m, Color col) { msg_ = m; msgColor_ = col; msgTime_ = 1.8f; }

    // --- saha ---
    void buildCourse() {
        course_.clear();
        std::mt19937 r(31 + hole_);
        auto U = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
        const char* trees[] = { "CommonTree_3", "CommonTree_5", "Pine_5", "Pine_2" };
        Vector3 ab = pin_; float len = Vector3Length(ab); Vector3 d = Vector3Scale(ab, 1.f / len); Vector3 sd = { d.z, 0, -d.x };
        for (float t = 8.f; t < len + 20.f; t += 9.f)
            for (float s : { -1.f, 1.f }) {
                Vector3 p = Vector3Add(Vector3Scale(d, t + U(-3, 3)), Vector3Scale(sd, s * U(16.f, 24.f)));
                course_.add(trees[r() % 4], p, U(0.7f, 1.0f), U(0, 6.28f));
                if (r() % 2) course_.add("Bush_Common_Flowers", Vector3Add(p, Vector3Scale(sd, -s * U(3.f, 5.f))), U(0.8f, 1.2f), U(0, 6.28f));
            }
        for (int i = 0; i < 8; ++i)   // yesilin arkasi
            course_.add(trees[r() % 4], Vector3Add(pin_, Vector3Add(Vector3Scale(d, U(20.f, 30.f)), Vector3Scale(sd, U(-25.f, 25.f)))), U(0.8f, 1.1f), U(0, 6.28f));
        const char* small[] = { "Flower_3_Group", "Flower_4_Group", "Grass_Wispy_Tall", "Clover_1" };
        for (int i = 0; i < 40; ++i) {
            float t = U(0.f, len), s = (r() % 2 ? 1.f : -1.f) * U(12.f, 16.f);
            course_.add(small[r() % 4], Vector3Add(Vector3Scale(d, t), Vector3Scale(sd, s)), U(0.3f, 0.45f), U(0, 6.28f));
        }
    }
    void drawCourse(float time) {
        // genel cim (parcali: sis kose basina)
        Vector3 c = { pin_.x * 0.5f, 0, pin_.z * 0.5f };
        for (float z = -40; z < 240; z += 20)
            for (float x = -120; x < 120; x += 20) r3d::ground(c.x + x, z, c.x + x + 20, z + 20, -0.03f, { 105, 190, 60, 255 });
        // fairway: tee'den pine parlak acik serit (parcali)
        Vector3 d = Vector3Normalize(pin_), sd = { d.z, 0, -d.x };
        float len = Vector3Length(pin_);
        for (float t = -6.f; t < len; t += 6.f) {
            Vector3 a = Vector3Scale(d, t), b = Vector3Scale(d, (std::min)(t + 6.f, len));
            Color col = static_cast<int>(t / 6.f) % 2 ? Color{ 140, 225, 85, 255 } : Color{ 150, 232, 95, 255 };   // bicilmis cim seritleri
            r3d::flatQuad(Vector3Add(Vector3Add(a, Vector3Scale(sd, -11.f)), { 0, -0.01f, 0 }), Vector3Add(Vector3Add(a, Vector3Scale(sd, 11.f)), { 0, -0.01f, 0 }),
                          Vector3Add(Vector3Add(b, Vector3Scale(sd, 11.f)), { 0, -0.01f, 0 }), Vector3Add(Vector3Add(b, Vector3Scale(sd, -11.f)), { 0, -0.01f, 0 }), col);
        }
        // tee alani
        r3d::outlineSuspended() = true;
        r3d::draw(r3d::cylinder(), r3d::trs({ 0, -0.03f, 0 }, { 2.2f, 0.04f, 2.2f }), { 175, 240, 120, 255 }, 0.6f);
        // yesil: parlak ve acik
        r3d::draw(r3d::cylinder(), r3d::trs({ pin_.x, -0.02f, pin_.z }, { GREEN_R, 0.03f, GREEN_R }), { 160, 245, 110, 255 }, 0.9f);
        // kum
        Vector3 b = bunkerPos();
        r3d::draw(r3d::cylinder(), r3d::trs({ b.x, -0.015f, b.z }, { 4.f, 0.03f, 2.5f }), { 250, 232, 170, 255 }, 0.3f);
        // su (parlak mavi gol)
        if (hole().water) {
            Vector3 w = waterPos();
            r3d::draw(r3d::cylinder(), r3d::trs({ w.x, -0.01f, w.z }, { 9.f, 0.03f, 5.f }), { 40, 170, 245, 255 }, 2.f);
            r3d::draw(r3d::cylinder(), r3d::trs({ w.x - 2.f, 0.005f, w.z - 1.f }, { 4.f, 0.01f, 1.2f }), { 140, 220, 255, 255 }, 2.f);
        }
        r3d::outlineSuspended() = false;
        // uzak tepeler ve bulutlar
        r3d::outlineSuspended() = true;   // uzak tepeler: sahaya degmesin, kontur cizilmesin
        r3d::ellipsoid({ c.x - 90, -22.f, pin_.z + 210 }, { 90, 40, 30 }, { 95, 190, 70, 255 });
        r3d::ellipsoid({ c.x + 90, -24.f, pin_.z + 220 }, { 100, 44, 30 }, { 85, 180, 65, 255 });
        r3d::outlineSuspended() = false;
        for (int i = 0; i < 5; ++i) aero::cloud({ c.x - 90.f + i * 45.f + std::fmod(time, 45.f), 45.f + (i % 2) * 8.f, pin_.z + 240.f }, 7.f);
        if (r3d::hasTexModel("CommonTree_3")) course_.draw();
        // tee arkasinda seyirciler icin ip ve direkler
        for (float s : { -1.f, 1.f })
            for (int i = 0; i < 6; ++i) {
                Vector3 p = { s * 5.5f, 0, -3.f + i * 4.f };
                r3d::rod(p, { p.x, 0.9f, p.z }, 0.03f, { 245, 245, 250, 255 }, 1.f);
                if (i < 5) r3d::rod({ p.x, 0.8f, p.z }, { p.x, 0.8f, p.z + 4.f }, 0.012f, { 30, 160, 240, 255 }, 1.f);
            }
    }
    void drawPin() {
        Vector3 p = pin_;
        r3d::draw(r3d::cylinder(), r3d::trs({ p.x, -0.005f, p.z }, { HOLE_R, 0.02f, HOLE_R }), { 20, 30, 20, 255 });
        r3d::rod({ p.x, 0, p.z }, { p.x, 2.4f, p.z }, 0.02f, { 250, 250, 250, 255 }, 1.f);
        float wave = std::sin(time_ * 3.f) * 0.08f;
        r3d::flatQuad({ p.x, 2.4f, p.z }, { p.x + 0.75f, 2.25f + wave, p.z + 0.05f }, { p.x + 0.75f, 2.0f + wave, p.z + 0.05f }, { p.x, 1.95f, p.z }, { 255, 70, 120, 255 });
        r3d::flatQuad({ p.x, 1.95f, p.z }, { p.x + 0.75f, 2.0f + wave, p.z + 0.05f }, { p.x + 0.75f, 2.25f + wave, p.z + 0.05f }, { p.x, 2.4f, p.z }, { 255, 70, 120, 255 });
    }
    void drawAimArrow(Vector3 d) {
        Vector3 s = { d.z, 0, -d.x };
        float len = onGreen_ ? 1.2f : 4.f;
        Vector3 a = Vector3Add(ball_.p, Vector3Scale(d, 0.3f)), b = Vector3Add(ball_.p, Vector3Scale(d, len));
        Color col = { 255, 255, 255, 170 };
        r3d::flatQuad(Vector3Add(Vector3Add(a, Vector3Scale(s, -0.06f)), { 0, 0.02f, 0 }), Vector3Add(Vector3Add(a, Vector3Scale(s, 0.06f)), { 0, 0.02f, 0 }),
                      Vector3Add(Vector3Add(b, Vector3Scale(s, 0.06f)), { 0, 0.02f, 0 }), Vector3Add(Vector3Add(b, Vector3Scale(s, -0.06f)), { 0, 0.02f, 0 }), col);
        Vector3 tip = Vector3Add(b, Vector3Scale(d, 0.5f));
        r3d::flatQuad(Vector3Add(Vector3Add(b, Vector3Scale(s, -0.25f)), { 0, 0.02f, 0 }), Vector3Add(Vector3Add(b, Vector3Scale(s, 0.25f)), { 0, 0.02f, 0 }),
                      Vector3Add(tip, { 0, 0.02f, 0 }), Vector3Add(tip, { 0, 0.02f, 0 }), col);
    }
    // sopa: birlesik ellerden asagi dogru; vurus sonrasi ileri yukari
    void drawClub(const Body3& b, GameContext& c) {
        Vector3 pl, fl, pr, fr;
        avatarHand(b, c.avatar, HandLeft, pl, fl);
        avatarHand(b, c.avatar, HandRight, pr, fr);
        Vector3 grip = Vector3Scale(Vector3Add(pl, pr), 0.5f);
        Vector3 sc = Vector3Scale(Vector3Add(b[ShoulderLeft], b[ShoulderRight]), 0.5f);
        Vector3 dir = Vector3Subtract(grip, sc);
        if (Vector3Length(dir) < 0.05f) dir = { 0, -1, 0 };
        dir = Vector3Normalize(dir);
        float L = onGreen_ ? 0.8f : 1.0f;
        if (state_ == State::Address || state_ == State::Ready) {   // hazirlikta sopanin ucu topun hemen arkasinda
            Vector3 toBall = Vector3Subtract(Vector3Add(ball_.p, { 0, 0.04f, 0 }), grip);
            float tl = Vector3Length(toBall);
            if (tl > 0.3f && tl < 1.6f) { dir = Vector3Scale(toBall, 1.f / tl); L = tl - 0.05f; }
        }
        Vector3 head = Vector3Add(grip, Vector3Scale(dir, L));
        r3d::rod(grip, head, 0.012f, { 200, 210, 225, 255 }, 1.6f);
        r3d::rod(Vector3Add(grip, Vector3Scale(dir, -0.05f)), Vector3Add(grip, Vector3Scale(dir, 0.18f)), 0.02f, { 30, 40, 60, 255 });
        r3d::ball(head, onGreen_ ? 0.045f : 0.06f, onGreen_ ? Color{ 200, 210, 225, 255 } : Color{ 30, 160, 240, 255 }, 1.8f);
    }
    void drawCrowd() {
        if (!r3d::hasModel("crowd_body")) return;
        struct Fan { Vector3 p; float yaw, phase, size; Color col; std::vector<Color> cb, cl, cr; };
        static std::vector<Fan> fans;
        if (fans.empty()) {
            static const Color aero[] = { { 40, 200, 240, 255 }, { 120, 220, 70, 255 }, { 90, 160, 255, 255 }, { 225, 240, 252, 255 },
                                          { 20, 190, 175, 255 }, { 150, 140, 255, 255 }, { 255, 150, 200, 255 }, { 60, 230, 160, 255 } };
            std::mt19937 r(9);
            std::uniform_real_distribution<float> U(0.f, 1.f);
            for (int row = 0; row < 2; ++row)
                for (int s = -1; s <= 1; s += 2)
                    for (int i = 0; i < 12; ++i)
                        if (U(r) > 0.15f) fans.push_back({ { s * (6.3f + row * 0.8f), 0.f, -3.f + (i + 0.4f * U(r)) * 1.7f },
                                                          s < 0 ? 0.f : PI, U(r) * 6.28f, 1.05f + 0.15f * U(r) + row * 0.08f, aero[r() % 8] });
        }
        const auto& bodyM = r3d::model("crowd_body");
        const auto& la = r3d::model("crowd_larm");
        const auto& ra = r3d::model("crowd_rarm");
        r3d::outlineSuspended() = true;
        const float t = time_, ex = std::clamp(cheer_ / 1.5f, 0.f, 1.f);
        const bool quiet = state_ == State::Backswing;   // vurus oncesi sessizlik
        for (auto& f : fans) {
            float ph = t * (ex > 0 ? 9.f : 2.f) + f.phase;
            float hop = ex * std::fabs(std::sin(ph)) * 0.3f + (1 - ex) * (quiet ? 0.f : 0.02f) * std::sin(ph);
            float sway = (1 - ex) * (quiet ? 0.f : 0.1f) * std::sin(t * 1.3f + f.phase);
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
    void drawHud(GameContext& c) {
        DrawRectangle(0, 0, VW, 64, { 0, 0, 0, 120 });
        text(c.fonts.bold, T("Puan ", "Score ") + std::to_string(score_), 24, 14, 34, { 255, 215, 80, 255 });
        const Hole& h = hole();
        textCenter(c.fonts.regular, T("Delik ", "Hole ") + std::to_string((std::min)(hole_ + 1, HOLES)) + "/" + std::to_string(HOLES) + "  ·  Par " + std::to_string(static_cast<int>(h.par)) +
                   "  ·  " + T("Vuruş ", "Stroke ") + std::to_string(strokes_), VW / 2.f, 18, 28, WHITE);
        float dist = Vector2Distance({ ball_.p.x, ball_.p.z }, { pin_.x, pin_.z });
        std::string ds = fmt1(dist) + " m";
        text(c.fonts.regular, ds, VW - 24 - textWidth(c.fonts.regular, ds, 28), 18, 28, { 200, 240, 255, 255 });
        // guc gostergesi (backswing sirasinda)
        if (state_ == State::Backswing) {
            float pw = std::clamp((maxLift_ - 0.4f) / 0.8f, 0.f, 1.f);
            DrawRectangleRounded({ VW - 70.f, VH / 2.f - 160, 26, 320 }, 1.f, 8, { 0, 0, 0, 130 });
            DrawRectangleRounded({ VW - 70.f, VH / 2.f + 160 - 320 * pw, 26, 320 * pw }, 1.f, 8, pw > 0.95f ? Color{ 255, 215, 80, 255 } : Color{ 120, 220, 255, 255 });
        }
        if (msgTime_ > 0) {
            float a = (std::min)(1.f, msgTime_ * 3.f), pop = 1.f + (std::max)(0.f, msgTime_ - 1.5f) * 1.5f;
            textCenterShadow(c.fonts.bold, msg_, VW / 2.f, VH * 0.2f, 54 * pop, ColorAlpha(msgColor_, a));
        }
        std::string hint;
        if (state_ == State::Address) hint = T("Ellerini birleştir, bel hizasında tut", "Join your hands at your waist");
        else if (state_ == State::Ready) hint = T("Nişan: gövdeni kaydır · Vuruş: elleri kaldır ve hızla indir", "Aim: shift your body · Swing: raise your hands, then swing down fast");
        if (!hint.empty() && c.body.valid && !over_ && nextHoleT_ <= 0) textCenterShadow(c.fonts.regular, hint, VW / 2.f, VH - 60.f, 30, WHITE);
    }

    int* best_ = nullptr;
    int hole_ = 0, score_ = 0, strokes_ = 0, strokesTotal_ = 0;
    bool over_ = false, onGreen_ = false;
    State state_ = State::Address;
    float liftHist_[12] = {};
    int histI_ = 0;
    float time_ = 0, stateT_ = 0, readyT_ = 0, maxLift_ = 0, aimYaw_ = 0, aim0_ = 0, msgTime_ = 0, cheer_ = 0, shake_ = 0, nextHoleT_ = 0;
    Ball ball_{};
    Vector3 pin_{}, lastSafe_{}, golferSpot_{}, camEye_{}, flyDir_{ 0, 0, 1 };
    std::vector<int> holeScores_;
    std::vector<Part> parts_;
    std::string msg_;
    Color msgColor_ = WHITE;
    r3d::Scenery course_;
    std::mt19937 rng_{ std::random_device{}() };
};
