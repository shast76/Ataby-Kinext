// Kinext - Aero Road (3D): hayali direksiyonla araba surme, her seviye paralel parkla biter.
// Ortamlar: Aero City (sehir), Aero Beach (sahil), Aero Woods (orman), Aero Desert (col).
//
// Kontrol (webcam'e uygun; derinlik gerektirmez):
//   - Direksiyon: iki elini onunde, direksiyon tutar gibi tut. Iki el arasindaki aci = direksiyon.
//   - Gaz: eller direksiyondayken (omuz-gogus hizasi) araba kendiliginden hizlanir.
//   - Fren: ellerini bel hizasina indir.
//   - Turbo: iki elini birden basinin ustune kaldir (turbo cubugu doluysa).
//   - Park: ayni direksiyon; sag elini tek basina basinin ustune kaldirip tutunca vites D <-> R degisir.
//
// Yol A'dan B'ye gider (tur yok); dunya parca parca yuklenir: araba ilerledikce onundeki parcalar
// arka planda kurulur, gectigi parcalar silinir (GTA tarzi akisla yukleme). Yarista 1. sahis kamera
// (direksiyon ve gosterge paneli), parkta 3. sahis kamera.
#pragma once
#include "games.hpp"
#include "avatar3d.hpp"
#include "aero.hpp"
#include <deque>

class AeroRoadGame : public Game {
public:
    explicit AeroRoadGame(int* best) : best_(best) {}

    void reset() override {
        state_ = State::Pick; env_ = -1; score_ = 0; over_ = false; time_ = 0; stateT_ = 0;
        chunks_.clear(); fans_.clear(); peds_.clear(); parts_.clear();
    }
    int score() const override { return score_; }
    bool finished() const override { return over_; }

    GameAction frame(GameContext& c) override {
        const float dt = (std::min)(c.dt, 0.05f);
        time_ += dt; stateT_ += dt;
        msgTime_ = (std::max)(0.f, msgTime_ - dt);
        cheer_ = (std::max)(0.f, cheer_ - dt);
        shake_ = (std::max)(0.f, shake_ - dt);
        if (state_ == State::Pick) return pickScreen(c);

        const bool present = c.body.valid;
        seated_ = c.seated;
        readHands(c.body, dt);

        // ---- dunya (ilk parcalar yukleme ekraninda, sonrakiler surerken) ----
        auto& L = r3d::light();
        setupLight();
        if (!ready_) {
            float prog = streamWorld(true);
            if (prog < 1.f) { loadingScreen(c, prog, T("Aero Road", "Aero Road")); return GameAction::None; }
            ready_ = true; stateT_ = 0;
        } else {
            streamWorld(false);
        }

        if (present && !over_) update(dt);

        // ---- kamera ----
        Camera3D cam = camera(dt);
        L.eye = cam.position;

        aero::beginKeepAlpha();
        aero::sky(c.time, 1060.f, 95.f);
        r3d::beginScene(cam);
        drawGround(cam.position);
        drawRoad(cam.position);
        for (auto& ch : chunks_) if (ch.scenery.built()) ch.scenery.draw();
        drawStatic();
        drawCrowd(cam.position);
        drawPedestrians(c, cam.position);
        drawCars(cam.position);
        if (state_ == State::Park || state_ == State::Done) drawParking();
        for (const auto& p : parts_) r3d::ballLo(p.p, 0.08f, ColorAlpha(p.color, (std::min)(1.f, p.life * 2.f)));
        if (firstPerson()) drawCockpit(cam, c);
        r3d::endScene();
        aero::endKeepAlpha();
        for (auto& p : parts_) { p.p = Vector3Add(p.p, Vector3Scale(p.v, dt)); p.v.y -= 9.f * dt; p.life -= dt; }
        parts_.erase(std::remove_if(parts_.begin(), parts_.end(), [](const Part& p) { return p.life <= 0; }), parts_.end());

        drawHud(c);
        if (!present && !over_) waitingForPlayer(c);
        if (over_) return resultScreen(c, parked_ ? T("Mükemmel yolculuk!", "Great drive!") : T("Yolculuk bitti", "Drive over"), score_, best_ ? *best_ : score_);
        return GameAction::None;
    }

private:
    // ---------------------------------------------------------------- tipler / sabitler
    enum class State { Pick, Countdown, Race, ToPark, Park, Done };
    enum Env { City, Beach, Woods, Desert, ENV_COUNT };
    struct Part { Vector3 p, v; float life; Color color; };
    struct Car { float s = 0, d = 0, v = 0, target = 0, lane = 0; int model = 0; Color tint = WHITE; bool done = false; };
    struct Chunk { int k; r3d::Scenery scenery; };
    struct Ped { float s, side, dir, speed, phase; int look; int act; };   // act: 0 yuru, 1 bekle, 2 bankta otur
    struct Fan { Vector3 p; float yaw, phase, size; Color col; std::vector<Color> cb, cl, cr; };

    static constexpr float STEP = 2.f;              // yol orneklemesi (m)
    static constexpr float RACE_LEN = 1500.f;       // yaris (bitis cizgisi) uzunlugu
    static constexpr float PARK_LEN = 160.f;        // bitisten sonra duz park sokagi
    static constexpr float HALF = 5.6f;             // yol yari genisligi (3 serit)
    static constexpr float CHUNK = 120.f;           // akisla yukleme parca boyu
    static constexpr float CAR_LEN = 4.4f, CAR_W = 2.2f, CAR_SCALE = 1.7f;   // modelin gercek genisligi ~2.2 m
    static constexpr float MAX_V = 30.f;            // ~108 km/s
    static constexpr int OPP = 3;

    const char* envName(int e) const {
        static const char* n[] = { "Aero City", "Aero Beach", "Aero Woods", "Aero Desert" };
        return n[std::clamp(e, 0, ENV_COUNT - 1)];
    }

    // ---------------------------------------------------------------- ortam secimi
    GameAction pickScreen(GameContext& c) {
        aero::beginKeepAlpha();
        aero::sky(c.time, 1060.f, 95.f);
        aero::endKeepAlpha();
        textCenterShadow(c.fonts.light, "Aero Road", VW / 2.f, 46, 64, WHITE);
        textCenterShadow(c.fonts.regular, T("Nerede sürmek istersin? Elini bir karenin üstünde tut.", "Where do you want to drive? Hold your hand over a tile."), VW / 2.f, 126, 28, WHITE);
        static const Color tileCol[] = { { 40, 160, 235, 255 }, { 20, 190, 200, 255 }, { 70, 170, 70, 255 }, { 235, 160, 60, 255 } };
        static const char* sub[][2] = { { "Şehir · park caddesi", "City · street parking" }, { "Sahil yolu · deniz", "Coast road · sea" },
                                        { "Orman · göl kenarı", "Forest · lake side" }, { "Çöl · geniş düzlükler", "Desert · open plains" } };
        const float tw = 270, th = 330, gap = 26, x0 = VW / 2.f - (4 * tw + 3 * gap) / 2.f, y0 = 190;
        for (int e = 0; e < ENV_COUNT; ++e) {
            Rectangle r = { x0 + e * (tw + gap), y0, tw, th };
            bool hover = c.ui.hovered(r);
            Rectangle rr = hover ? Rectangle{ r.x - 6, r.y - 6, r.width + 12, r.height + 12 } : r;
            DrawRectangleRec(rr, tileCol[e]);
            DrawRectangleGradientV(static_cast<int>(rr.x), static_cast<int>(rr.y), static_cast<int>(rr.width), static_cast<int>(rr.height * 0.45f), { 255, 255, 255, 70 }, { 255, 255, 255, 0 });
            drawEnvIcon(e, { rr.x + rr.width / 2, rr.y + rr.height * 0.42f }, rr.width * 0.32f);
            text(c.fonts.light, envName(e), rr.x + 18, rr.y + rr.height - 92, 34, WHITE);
            text(c.fonts.regular, T(sub[e][0], sub[e][1]), rr.x + 18, rr.y + rr.height - 46, 20, { 235, 245, 255, 255 });
            if (c.ui.select(std::string("aero_env_") + std::to_string(e), r)) startEnv(e);
        }
        if (backPressed()) return GameAction::Exit;
        return GameAction::None;
    }
    void drawEnvIcon(int e, Vector2 p, float s) {
        switch (e) {
        case City:
            for (int i = 0; i < 4; ++i) {
                float h = s * (0.8f + 0.35f * ((i * 7) % 3)), w = s * 0.38f, x = p.x - s * 0.85f + i * w * 1.15f;
                DrawRectangleRec({ x, p.y + s * 0.6f - h, w, h }, { 230, 245, 255, 230 });
                for (float wy = p.y + s * 0.6f - h + 8; wy < p.y + s * 0.5f; wy += 14) DrawRectangleRec({ x + 6, wy, w - 12, 6 }, { 120, 200, 255, 255 });
            }
            break;
        case Beach:
            DrawCircleV({ p.x + s * 0.4f, p.y - s * 0.35f }, s * 0.3f, { 255, 240, 150, 255 });
            DrawRectangleRec({ p.x - s, p.y + s * 0.2f, 2 * s, s * 0.45f }, { 90, 210, 245, 255 });
            DrawRectangleRec({ p.x - s, p.y + s * 0.55f, 2 * s, s * 0.2f }, { 250, 230, 170, 255 });
            break;
        case Woods:
            for (int i = 0; i < 3; ++i) {
                float x = p.x - s * 0.6f + i * s * 0.6f, h = s * (0.9f + 0.2f * (i % 2));
                DrawTriangle({ x, p.y - h * 0.6f }, { x - s * 0.32f, p.y + s * 0.45f }, { x + s * 0.32f, p.y + s * 0.45f }, { 40, 120, 50, 255 });
            }
            break;
        default:
            DrawCircleV({ p.x - s * 0.3f, p.y - s * 0.3f }, s * 0.3f, { 255, 220, 120, 255 });
            DrawTriangle({ p.x + s * 0.4f, p.y - s * 0.1f }, { p.x - s * 0.2f, p.y + s * 0.6f }, { p.x + s, p.y + s * 0.6f }, { 200, 120, 60, 255 });
            break;
        }
    }

    void startEnv(int e) {
        env_ = e;
        std::mt19937 r(101 + e * 17);
        buildRoad(r);
        player_ = Car{}; player_.s = 12.f; player_.d = 1.9f; player_.v = 0;
        opp_.clear();
        const int models[] = { 1, 2, 3, 5, 7 };
        const Color tints[] = { { 255, 255, 255, 255 }, { 255, 255, 255, 255 }, { 255, 255, 255, 255 } };
        for (int i = 0; i < OPP; ++i) {
            Car o; o.s = 12.f + 8.f + i * 9.f; o.lane = (i % 3) - 1; o.d = o.lane * 3.6f; o.model = models[i % 5]; o.tint = tints[i % 3];
            o.target = 22.f + i * 1.6f;
            opp_.push_back(o);
        }
        finishOrder_.clear();
        boost_ = 0.3f; boostT_ = 0; bumps_ = 0; parked_ = false; raceTime_ = 0; place_ = 0;
        parkTime_ = 0; parkBumps_ = 0; reverse_ = false; gearHold_ = 0; settleT_ = 0;
        chunks_.clear(); fans_.clear(); makePeds();
        ready_ = false; state_ = State::Countdown; stateT_ = 0;
    }

    // ---------------------------------------------------------------- yol
    std::vector<Vector3> P_, T_;     // merkez ve yon (her STEP metrede)
    std::vector<float> K_;           // egrilik (1/m) - virajda araba disari kayar
    void buildRoad(std::mt19937& r) {
        std::uniform_real_distribution<float> U(0.f, 1.f);
        const int n = static_cast<int>((RACE_LEN + PARK_LEN + 400.f) / STEP);
        P_.assign(n, {}); T_.assign(n, {}); K_.assign(n, 0.f);
        // yumusak virajlar: birkac sinusun toplami (bastaki 60 m ve park sokagi duz)
        float a1 = 0.0035f + U(r) * 0.002f, a2 = 0.002f + U(r) * 0.002f, p1 = U(r) * 6.28f, p2 = U(r) * 6.28f;
        float hdg = 0;
        Vector3 p = { 0, 0, 0 };
        for (int i = 0; i < n; ++i) {
            float s = i * STEP;
            float fade = std::clamp((s - 60.f) / 80.f, 0.f, 1.f) * std::clamp((RACE_LEN - 40.f - s) / 120.f, 0.f, 1.f);
            float k = fade * (a1 * std::sin(s / 170.f + p1) + a2 * std::sin(s / 61.f + p2));
            K_[i] = k;
            hdg += k * STEP;
            Vector3 t = { std::sin(hdg), 0, std::cos(hdg) };
            P_[i] = p; T_[i] = t;
            p = Vector3Add(p, Vector3Scale(t, STEP));
        }
    }
    int idx(float s) const { return std::clamp(static_cast<int>(s / STEP), 0, static_cast<int>(P_.size()) - 2); }
    Vector3 center(float s) const {
        int i = idx(s); float f = std::clamp(s / STEP - i, 0.f, 1.f);
        return Vector3Lerp(P_[i], P_[i + 1], f);
    }
    Vector3 tangent(float s) const {
        int i = idx(s); float f = std::clamp(s / STEP - i, 0.f, 1.f);
        return Vector3Normalize(Vector3Lerp(T_[i], T_[i + 1], f));
    }
    static Vector3 rightOf(Vector3 t) { return { t.z, 0, -t.x }; }
    Vector3 at(float s, float d) const { return Vector3Add(center(s), Vector3Scale(rightOf(tangent(s)), d)); }
    float heading(float s) const { Vector3 t = tangent(s); return std::atan2(t.x, t.z); }

    // ---------------------------------------------------------------- akisla yukleme
    // Pencere: arkada 40 m, onde 330 m. Eksik parcalar eklenir ve her karede biraz kurulur.
    float streamWorld(bool initial) {
        float s = state_ == State::Park || state_ == State::Done ? RACE_LEN + 40.f : player_.s;
        int k0 = (std::max)(0, static_cast<int>((s - 40.f) / CHUNK));
        int k1 = static_cast<int>((s + 330.f) / CHUNK);
        while (!chunks_.empty() && chunks_.front().k < k0) chunks_.pop_front();   // gecilen yerler silinir
        for (int k = k0; k <= k1; ++k) {
            bool have = false;
            for (auto& ch : chunks_) if (ch.k == k) { have = true; break; }
            if (!have && k * CHUNK < RACE_LEN + PARK_LEN + 200.f) {
                chunks_.emplace_back();
                chunks_.back().k = k;
                populate(chunks_.back());
            }
        }
        // (parcalar her zaman artan sirada eklenir; Scenery GPU kaynagi tasidigi icin siralama/kopyalama yok)
        // kurulum: en yakin kurulmamis parca, karede sinirli sayida model (oyun takilmasin)
        r3d::Lighting& L = r3d::light();
        Color keepFog = L.fogColor; L.fogColor.a = 0;   // sissiz pisir (kamera hareket ediyor)
        int done = 0, total = 0;
        for (auto& ch : chunks_) {
            ++total;
            if (ch.scenery.built() || ch.scenery.empty()) { ++done; continue; }
            Vector3 ref = Vector3Add(center(ch.k * CHUNK + CHUNK / 2), { 0, 2.f, 0 });
            ch.scenery.buildStep(ref, initial ? 40 : 6);
            if (ch.scenery.built()) ++done;
            break;
        }
        L.fogColor = keepFog;
        // ilk yukleme: oyuncunun etrafindaki ilk 3 parca hazir olunca baslar
        int need = (std::min)(3, total), ok = 0;
        for (int i = 0; i < need; ++i) if (chunks_[i].scenery.built() || chunks_[i].scenery.empty()) ++ok;
        (void)done;
        return need ? static_cast<float>(ok) / need : 1.f;
    }

    void populate(Chunk& ch) {
        std::mt19937 r(1000 + ch.k * 31 + env_ * 7);
        auto U = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
        float s0 = ch.k * CHUNK, s1 = s0 + CHUNK;
        auto place = [&](const char* name, float s, float d, float scale, float yawOff, Color tint = WHITE) {
            ch.scenery.add(name, at(s, d), scale, heading(s) + yawOff, tint);
        };
        const bool parkZone = s1 > RACE_LEN;
        switch (env_) {
        case City: {
            static const char* bld[] = { "ci_building-a", "ci_building-b", "ci_building-c", "ci_building-d", "ci_building-e", "ci_building-f",
                                         "ci_building-g", "ci_building-h", "ci_building-i", "ci_building-j", "ci_building-k", "ci_building-l",
                                         "ci_building-m", "ci_building-n", "ci_building-o", "ci_building-p", "ci_building-q", "ci_building-r" };
            for (float s = s0 + U(0, 6); s < s1; s += U(15.f, 21.f))
                for (float side : { -1.f, 1.f }) {
                    float sc = U(8.f, 10.5f);
                    place(bld[r() % 18], s, side * (HALF + 13.f + U(0, 5)), sc, side > 0 ? -PI / 2 : PI / 2);
                }
            for (float s = s0; s < s1; s += 24.f)
                for (float side : { -1.f, 1.f }) place("rk_lightPostModern", s + (side > 0 ? 12.f : 0.f), side * (HALF + 3.6f), 7.f, side > 0 ? 0.f : PI);
            for (float s = s0 + 6.f; s < s1; s += 24.f)
                for (float side : { -1.f, 1.f }) if (r() % 3) place("rk_treeLarge", s + U(0, 6), side * (HALF + 5.2f), U(3.5f, 4.5f), U(0, 6.28f));
            if (ch.k % 2 == 1) place("rk_billboard", s0 + 60.f, -(HALF + 9.f), 7.f, PI / 2);
            if (ch.k == 0) place("rk_billboardLow", s0 + 30.f, HALF + 9.f, 6.f, -PI / 2);
            break;
        }
        case Beach: {
            const char* trees[] = { "CommonTree_3", "CommonTree_5", "rk_treeLarge" };
            for (float s = s0 + U(0, 8); s < s1; s += U(10.f, 16.f)) {
                const char* t = trees[r() % 3];
                bool kenney = t[0] == 'r';
                place(t, s, -(HALF + U(6.f, 22.f)), kenney ? U(4.f, 5.f) : U(0.7f, 1.f), U(0, 6.28f));
            }
            for (float s = s0 + 4; s < s1; s += U(18.f, 30.f)) place("Rock_Medium_1", s, HALF + U(4.f, 9.f), U(1.f, 2.f), U(0, 6.28f));
            for (float s = s0; s < s1; s += 30.f) place("rk_lightPostModern", s, -(HALF + 2.2f), 7.f, PI);
            break;
        }
        case Woods: {
            const char* trees[] = { "Pine_2", "Pine_5", "CommonTree_1", "CommonTree_3", "CommonTree_5" };
            for (float s = s0 + U(0, 4); s < s1; s += U(4.f, 7.f))
                for (float side : { -1.f, 1.f }) {
                    float d = side * (HALF + U(5.f, 30.f));
                    place(trees[r() % 5], s, d, U(0.8f, 1.15f), U(0, 6.28f));
                }
            for (float s = s0 + 3; s < s1; s += U(6.f, 12.f)) {
                float side = r() % 2 ? 1.f : -1.f;
                const char* sm[] = { "Bush_Common_Flowers", "Fern_1", "Rock_Medium_2", "Plant_7_Big" };
                place(sm[r() % 4], s, side * (HALF + U(2.f, 6.f)), U(0.6f, 1.f), U(0, 6.28f));
            }
            break;
        }
        default: {   // col
            for (float s = s0 + U(0, 10); s < s1; s += U(12.f, 22.f)) {
                float side = r() % 2 ? 1.f : -1.f;
                place(r() % 2 ? "Rock_Medium_1" : "Rock_Medium_2", s, side * (HALF + U(5.f, 40.f)), U(1.5f, 5.f), U(0, 6.28f), { 255, 215, 170, 255 });
            }
            for (float s = s0; s < s1; s += 20.f) place("rk_pylon", s, (s / 20.f) == std::floor(s / 40.f) * 2 ? HALF + 1.2f : -(HALF + 1.2f), 2.f, 0);
            break;
        }
        }
        // start ve bitis: tribunler (Kenney Racing Kit) + bayraklar
        if (s0 <= 20.f) {
            for (float side : { -1.f, 1.f })
                for (int i = 0; i < 3; ++i) place("rk_grandStandCovered", 38.f + i * 9.f, side * (HALF + 24.f), 6.f, side > 0 ? -PI / 2 : PI / 2);
            place("rk_overheadLights", 60.f, 0, 12.f, 0);
        }
        if (s0 <= RACE_LEN && RACE_LEN < s1) {
            for (float side : { -1.f, 1.f }) place("rk_bannerTowerGreen", RACE_LEN, side * (HALF + 1.5f), 8.f, 0);
            place("rk_flagCheckers", RACE_LEN - 6.f, HALF + 2.5f, 6.f, -PI / 2);
        }
        if (parkZone && env_ != City) {   // sehir disinda park sokagina birkac bina / cit
            for (float s = (std::max)(s0, RACE_LEN + 20.f); s < (std::min)(s1, RACE_LEN + PARK_LEN); s += 18.f)
                place("rk_fenceStraight", s, HALF + 5.f, 9.f, -PI / 2);
        }
    }

    // ---------------------------------------------------------------- girdi
    float steer_ = 0;          // -1 sol .. 1 sag
    bool seated_ = false, brakeHold_ = false;
    float steerRaw_ = 0;
    float throttle_ = 0, brakeAmt_ = 0, hitCool_ = 0;
    bool onWheel_ = false, braking_ = false, handsUp_ = false, rightUp_ = false;
    void readHands(const Skeleton& b, float dt) {
        onWheel_ = braking_ = handsUp_ = rightUp_ = false;
        if (!b.valid) { steer_ *= 0.9f; return; }
        Vector2 l = { b[HandLeft].x, b[HandLeft].y }, rr = { b[HandRight].x, b[HandRight].y };
        Vector2 sl = { b[ShoulderLeft].x, b[ShoulderLeft].y }, sr = { b[ShoulderRight].x, b[ShoulderRight].y };
        float shoulderY = (sl.y + sr.y) / 2, hipY = b[HipCenter].y, headY = b[Head].y;
        // oturarak: kalca masa/sandalye arkasinda kalabilir; omuz genisliginden tahmin edilir
        if (seated_ || !(hipY > shoulderY + 0.03f)) hipY = shoulderY + (std::max)(0.08f, std::fabs(sr.x - sl.x)) * 1.35f;
        float torso = (std::max)(0.05f, hipY - shoulderY);
        float midY = (l.y + rr.y) / 2;
        handsUp_ = l.y < headY - torso * 0.1f && rr.y < headY - torso * 0.1f;
        rightUp_ = rr.y < headY - torso * 0.15f && l.y > shoulderY;
        // eller omuz hizasinda = tam gaz, gogus = hafif gaz, karin = bos, bel = fren
        float rel = (midY - shoulderY) / torso;              // 0 omuz .. 1 kalca
        float brakeLine = braking_ ? 0.72f : 0.8f;            // histerezis: fren sinirda titremesin
        bool wasBraking = brakeHold_;
        brakeHold_ = !handsUp_ && rel > brakeLine;
        (void)wasBraking;
        braking_ = brakeHold_;
        onWheel_ = !handsUp_ && !braking_;
        float g = std::clamp((0.65f - rel) / 0.45f, 0.f, 1.f);   // rel 0.2 -> 1, rel 0.65 -> 0
        throttle_ += ((onWheel_ ? g : 0.f) - throttle_) * (std::min)(1.f, dt * 6.f);
        brakeAmt_ = braking_ ? std::clamp((rel - brakeLine) / 0.2f + 0.5f, 0.5f, 1.f) : 0.f;
        // direksiyon: sol elden saga elin acisi (ekranda y asagi: sag el asagi = saga don)
        float ang = std::atan2(rr.y - l.y, rr.x - l.x);
        float raw = onWheel_ ? std::clamp(-ang / 0.7f, -1.f, 1.f) : 0.f;
        const float dead = 0.08f;                                     // kucuk el titremesi direksiyonu oynatmasin
        float mag = std::fabs(raw) < dead ? 0.f : (std::fabs(raw) - dead) / (1.f - dead);
        float target = std::copysign(mag * mag * 0.4f + mag * 0.6f, raw);   // ortada ince, kenarda keskin
        steerRaw_ += (target - steerRaw_) * (std::min)(1.f, dt * 14.f);    // titresim filtresi
        steer_ += (steerRaw_ - steer_) * (std::min)(1.f, dt * 8.f);
    }

    // ---------------------------------------------------------------- guncelleme
    void update(float dt) {
        switch (state_) {
        case State::Countdown:
            if (stateT_ > 3.f) { state_ = State::Race; stateT_ = 0; say(T("BAŞLA!", "GO!"), { 120, 255, 120, 255 }); cheer_ = 2.f; }
            updateOpponents(dt, false);
            break;
        case State::Race:
            raceTime_ += dt;
            updatePlayerRace(dt);
            updateOpponents(dt, true);
            if (player_.s >= RACE_LEN) finishRace();
            break;
        case State::ToPark:
            updatePlayerRace(dt);
            updateOpponents(dt, true);
            if (stateT_ > 2.5f) beginPark();
            break;
        case State::Park:
            updatePark(dt);
            updateOpponents(dt, true);
            break;
        case State::Done:
            if (stateT_ > 3.5f && !over_) { over_ = true; if (best_ && score_ > *best_) *best_ = score_; }
            break;
        default: break;
        }
    }

    void updatePlayerRace(float dt) {
        Car& p = player_;
        hitCool_ = (std::max)(0.f, hitCool_ - dt);
        // turbo: iki el basin ustunde ve cubuk dolu
        if (handsUp_ && boost_ >= 1.f && boostT_ <= 0 && state_ == State::Race) { boostT_ = 2.2f; boost_ = 0; say(T("TURBO!", "BOOST!"), { 120, 220, 255, 255 }); cheer_ = 1.f; }
        float acc;
        if (state_ == State::ToPark) acc = p.v > 9.f ? -6.f : 0.f;                 // bitisten sonra kendisi yavaslar
        else if (boostT_ > 0) { boostT_ -= dt; acc = p.v < MAX_V + 9.f ? 14.f : 0.f; }
        else if (braking_) acc = -22.f * brakeAmt_;                                 // fren: guclu ve net
        else {
            // gaz: ne kadar yukarida o kadar hizli; gaz azalinca motor freni
            float want = MAX_V * throttle_;
            acc = p.v < want ? 4.f + 5.f * throttle_ * (1.f - p.v / (MAX_V + 1.f)) : -3.5f;
        }
        p.v = std::clamp(p.v + acc * dt, 0.f, MAX_V + 9.f);
        if (boostT_ <= 0 && p.v > MAX_V && !braking_) p.v = (std::max)(MAX_V, p.v - 6.f * dt);
        if (state_ == State::Race) boost_ = (std::min)(1.f, boost_ + dt * (p.v > 20.f ? 0.07f : 0.03f));
        // yanal hareket: direksiyon + virajda disari kayma (direksiyonla karsilanir)
        float k = K_[idx(p.s)];
        float lat = steer_ * 0.32f * p.v - k * p.v * p.v * 0.55f;
        if (state_ == State::ToPark) lat = (1.0f - p.d) * 1.5f;          // park sokagina sag seride kendisi gecer
        p.d += lat * dt;
        // yol disi: yavaslatir, kenarda durdurur
        if (std::fabs(p.d) > HALF - 0.9f) p.v = (std::max)(0.f, p.v - 10.f * dt);
        if (std::fabs(p.d) > HALF + 0.4f) { p.d = std::copysign(HALF + 0.4f, p.d); if (p.v > 8.f) { bump(); } }
        p.s += p.v * dt;
        // rakiplerle temas
        for (auto& o : opp_) {
            float ds = o.s - p.s, dd = o.d - p.d;
            if (std::fabs(ds) < CAR_LEN && std::fabs(dd) < CAR_W) {
                // ust uste binmesin: yandan carpma ise yana, arkadan ise geri itilir
                if (std::fabs(dd) / CAR_W > std::fabs(ds) / CAR_LEN) {
                    float push = dd > 0 ? -1.f : 1.f, over = CAR_W - std::fabs(dd);
                    p.d += push * over * 0.6f; o.d -= push * over * 0.4f;
                } else if (ds > 0) { p.s = o.s - CAR_LEN; }      // arkadan vurduk
                else { o.s = p.s - CAR_LEN; }                     // bize arkadan vurdu
                if (hitCool_ <= 0) {
                    float rel = std::fabs(p.v - o.v);
                    if (ds > 0) { float pv = p.v; p.v = o.v * 0.7f; o.v = (std::max)(o.v, pv * 0.9f); }
                    else { p.v = (std::max)(p.v, o.v * 0.8f); o.v *= 0.6f; }
                    p.v *= 0.85f;
                    shake_ = 0.6f + std::clamp(rel / 20.f, 0.f, 0.6f); ++bumps_;
                    score_ = (std::max)(0, score_ - 25);
                    Vector3 hp = at((p.s + o.s) / 2, (p.d + o.d) / 2); hp.y = 0.7f;
                    burst(hp, { 255, 200, 90, 255 }, 18);
                    say(T("ÇARPIŞMA!", "CRASH!"), { 255, 120, 100, 255 });
                    hitCool_ = 0.8f;
                }
            }
        }
    }

    void updateOpponents(float dt, bool go) {
        for (auto& o : opp_) {
            float tv = go ? o.target : 0.f;
            if (go && !o.done) {
                // lastik bant: oyuncudan cok gerideyse biraz hizlanir, cok ondeyse yavaslar
                float gap = player_.s - o.s;
                tv += std::clamp(gap * 0.05f, -4.f, 5.f);
                if (o.s > RACE_LEN) { o.done = true; finishOrder_.push_back(static_cast<int>(&o - &opp_[0])); }
            }
            if (o.done) tv = 14.f;   // bitisten sonra sakin hizla yoluna devam eder
            o.v += std::clamp(tv - o.v, -6.f * dt, 5.f * dt);
            // seritte kal, viraja gore hafif ice
            float wantD = o.lane * 3.6f;
            o.d += (wantD - o.d) * (std::min)(1.f, dt * 1.5f);
            o.s += o.v * dt;
            
        }
    }

    void finishRace() {
        int ahead = static_cast<int>(finishOrder_.size());
        place_ = ahead + 1;
        int racePts = (4 - place_) * 250 + 250;
        score_ += racePts;
        say(place_ == 1 ? std::string(T("1. OLDUN!", "1ST PLACE!")) : std::to_string(place_) + T(". oldun", ". place"), place_ == 1 ? Color{ 255, 215, 80, 255 } : WHITE);
        cheer_ = 3.f;
        burst(at(RACE_LEN, player_.d), { 255, 225, 60, 255 }, 40);
        state_ = State::ToPark; stateT_ = 0;
    }

    // ---------------------------------------------------------------- park
    // Park sokagi bitisten sonra duz. Hedef bosluk sag seritte, iki park etmis araba arasinda.
    float slotS() const { return RACE_LEN + 75.f; }
    float slotD() const { return HALF - 1.35f; }
    float slotLen() const { return 7.6f; }
    Vector3 pPos_{}; float pYaw_ = 0, pV_ = 0, pSteer_ = 0;
    bool reverse_ = false; float gearHold_ = 0, settleT_ = 0, parkTime_ = 0; int parkBumps_ = 0;

    void beginPark() {
        state_ = State::Park; stateT_ = 0;
        pPos_ = at(player_.s, player_.d); pYaw_ = heading(player_.s); pV_ = (std::min)(player_.v, 4.f);
        say(T("Şimdi paralel park!", "Now parallel park!"), { 120, 220, 255, 255 });
    }
    // aracin park sokagi koordinatlari: along (s), lateral (d), yaw farki
    void parkLocal(Vector3 p, float yaw, float& s, float& d, float& dy) const {
        Vector3 c0 = center(RACE_LEN), t = tangent(RACE_LEN + 10.f), rgt = rightOf(t);
        Vector3 v = Vector3Subtract(p, c0);
        s = RACE_LEN + Vector3DotProduct(v, t); d = Vector3DotProduct(v, rgt);
        dy = yaw - std::atan2(t.x, t.z);
        while (dy > PI) dy -= 2 * PI;
        while (dy < -PI) dy += 2 * PI;
    }
    void updatePark(float dt) {
        parkTime_ += dt;
        // vites: sag el tek basina yukarida tutulursa D <-> R
        if (rightUp_) { gearHold_ += dt; if (gearHold_ > 0.6f) { reverse_ = !reverse_; gearHold_ = -10.f; say(reverse_ ? T("Geri vites", "Reverse") : T("İleri vites", "Drive"), WHITE); } }
        else if (gearHold_ < 0 || gearHold_ > 0) gearHold_ = 0;
        float tv = onWheel_ ? (reverse_ ? -2.2f : 2.8f) : 0.f;
        pV_ += std::clamp(tv - pV_, -5.f * dt, 2.5f * dt);
        pSteer_ = steer_ * 0.62f;   // tekerlek acisi (rad)
        // bisiklet modeli
        const float wb = 2.6f;
        pYaw_ -= pV_ / wb * std::tan(pSteer_) * dt;
        Vector3 f = { std::sin(pYaw_), 0, std::cos(pYaw_) };
        Vector3 np = Vector3Add(pPos_, Vector3Scale(f, pV_ * dt));
        // carpisma: kaldirim ve park etmis arabalar (aracin on/arka kose noktalari)
        float s, d, dy;
        parkLocal(np, pYaw_, s, d, dy);
        bool hit = false;
        Vector3 rgt = { f.z, 0, -f.x };
        for (float a : { -CAR_LEN / 2, CAR_LEN / 2 })
            for (float b : { -CAR_W / 2, CAR_W / 2 }) {
                Vector3 q = Vector3Add(np, Vector3Add(Vector3Scale(f, a), Vector3Scale(rgt, b)));
                float qs, qd, qy; parkLocal(q, pYaw_, qs, qd, qy);
                if (qd > HALF + 0.15f || qd < -HALF - 3.f) hit = true;                     // kaldirim / karsi kenar
                for (float cs : allParked())
                    if (std::fabs(qs - cs) < CAR_LEN / 2 && std::fabs(qd - slotD()) < CAR_W / 2) hit = true;
            }
        if (hit) { if (std::fabs(pV_) > 0.3f) { ++parkBumps_; bump(); } pV_ = -pV_ * 0.2f; }
        else pPos_ = np;
        // basari: bosluga tam yerlesti ve durdu
        parkLocal(pPos_, pYaw_, s, d, dy);
        float slack = (slotLen() - CAR_LEN) / 2;
        bool inside = std::fabs(s - slotS()) < slack + 0.25f && std::fabs(d - slotD()) < 0.55f && std::fabs(dy) < 0.2f;
        settleT_ = inside && std::fabs(pV_) < 0.25f ? settleT_ + dt : 0.f;
        if (settleT_ > 1.2f) {
            parked_ = true;
            int pts = (std::max)(200, 1000 - static_cast<int>(parkTime_ * 8.f) - parkBumps_ * 120 - static_cast<int>(std::fabs(dy) * 600.f));
            score_ += pts;
            stars_ = pts > 800 ? 3 : pts > 550 ? 2 : 1;
            say(stars_ == 3 ? T("MÜKEMMEL PARK!", "PERFECT PARKING!") : T("Park ettin!", "Parked!"), { 255, 215, 80, 255 });
            cheer_ = 3.5f;
            burst(Vector3Add(pPos_, { 0, 1.5f, 0 }), { 255, 225, 60, 255 }, 50);
            state_ = State::Done; stateT_ = 0;
        } else if (parkTime_ > 90.f) {
            stars_ = 0;
            say(T("Süre doldu", "Time's up"), WHITE);
            state_ = State::Done; stateT_ = 0;
        }
    }
    // bosluga komsu iki araba
    std::vector<float> parkedCars() const { return { slotS() - slotLen() / 2 - CAR_LEN / 2 - 0.2f, slotS() + slotLen() / 2 + CAR_LEN / 2 + 0.2f }; }
    // sokaktaki butun park etmis arabalar (carpisma ve cizim ayni listeyi kullanir)
    std::vector<float> allParked() const {
        std::vector<float> v = parkedCars();
        for (float cs = RACE_LEN + 25.f; cs < slotS() - 15.f; cs += 7.f) v.push_back(cs);
        for (float cs = slotS() + 18.f; cs < RACE_LEN + PARK_LEN - 10.f; cs += 7.f) v.push_back(cs);
        return v;
    }

    // ---------------------------------------------------------------- kamera
    bool firstPerson() const { return state_ == State::Countdown || state_ == State::Race || (state_ == State::ToPark && stateT_ < 1.2f); }
    Vector3 camPos_{}, camTgt_{};
    Camera3D camera(float dt) {
        Vector3 eye, tgt;
        if (firstPerson()) {
            Vector3 t = tangent(player_.s);
            float yawOff = steer_ * 0.12f;
            Vector3 dir = { std::sin(std::atan2(t.x, t.z) + yawOff), 0, std::cos(std::atan2(t.x, t.z) + yawOff) };
            Vector3 base = at(player_.s, player_.d);
            eye = Vector3Add(base, { 0, 1.2f, 0 });
            tgt = Vector3Add(eye, Vector3Add(Vector3Scale(dir, 12.f), { 0, -0.6f, 0 }));
            camPos_ = eye; camTgt_ = tgt;
        } else {
            Vector3 p, f;
            if (state_ == State::ToPark) { p = at(player_.s, player_.d); f = tangent(player_.s); }
            else { p = pPos_; f = { std::sin(pYaw_), 0, std::cos(pYaw_) }; }
            // arkadan ve yukaridan; parkta aracin sol arkasindan, boslugu gorecek sekilde
            Vector3 want = Vector3Add(Vector3Subtract(p, Vector3Scale(f, 7.5f)), { 0, 5.2f, 0 });
            if (state_ == State::Park || state_ == State::Done) want = Vector3Add(want, Vector3Scale(rightOf(tangent(RACE_LEN + 10.f)), -2.5f));
            float k = (std::min)(1.f, dt * 3.f);
            camPos_ = Vector3Lerp(camPos_, want, k);
            camTgt_ = Vector3Lerp(camTgt_, Vector3Add(p, Vector3Scale(f, 3.f)), k);
            eye = camPos_; tgt = camTgt_;
        }
        if (shake_ > 0) { eye.y += std::sin(time_ * 60.f) * shake_ * 0.06f; eye.x += std::cos(time_ * 47.f) * shake_ * 0.04f; }
        return Camera3D{ eye, tgt, { 0, 1, 0 }, firstPerson() ? 68.f : 55.f, CAMERA_PERSPECTIVE };
    }

    // ---------------------------------------------------------------- cizim
    struct EnvLook { Color ground, verge, verge2; bool sidewalk; Color fog; };
    EnvLook look() const {
        switch (env_) {
        case City:   return { { 120, 200, 90, 255 }, { 215, 222, 232, 255 }, { 190, 200, 212, 255 }, true, { 190, 228, 255, 255 } };
        case Beach:  return { { 250, 228, 165, 255 }, { 250, 232, 175, 255 }, { 240, 220, 160, 255 }, false, { 200, 236, 255, 255 } };
        case Woods:  return { { 95, 175, 70, 255 }, { 110, 185, 80, 255 }, { 100, 175, 72, 255 }, false, { 185, 225, 230, 255 } };
        default:     return { { 240, 200, 140, 255 }, { 236, 196, 138, 255 }, { 228, 188, 130, 255 }, false, { 255, 226, 190, 255 } };
        }
    }
    void setupLight() {
        auto& L = r3d::light();
        L.sun = Vector3Normalize({ 0.4f, 1.f, -0.5f }); L.fill = Vector3Normalize({ -0.6f, 0.4f, 0.5f });
        L.ambient = 0.56f; L.sunK = 0.55f; L.fillK = 0.22f; L.specK = 0.6f; L.shininess = 28.f;
        L.fogColor = env_ >= 0 ? look().fog : Color{ 178, 228, 255, 255 }; L.fogStart = 110.f; L.fogEnd = 300.f;
    }
    void drawGround(Vector3 eye) {
        // kameranin etrafinda 40 m'lik karolar (sis kose basina hesaplanir)
        Color g = look().ground;
        float cx = std::floor(eye.x / 40.f) * 40.f, cz = std::floor(eye.z / 40.f) * 40.f;
        for (float z = cz - 280; z <= cz + 280; z += 40)
            for (float x = cx - 280; x <= cx + 280; x += 40) r3d::ground(x, z, x + 40, z + 40, -0.05f, g);
        if (env_ == Beach) {   // deniz: yolun sag tarafinda parlak mavi
            float s0 = (std::max)(0.f, player_.s - 60.f);
            for (float s = s0; s < s0 + 360.f; s += 12.f) {
                Vector3 a = at(s, HALF + 12.f), b = at(s + 12.f, HALF + 12.f), a2 = at(s, HALF + 260.f), b2 = at(s + 12.f, HALF + 260.f);
                a.y = b.y = a2.y = b2.y = -0.02f;
                r3d::flatQuad(a, a2, b2, b, { 40, 175, 240, 255 });
                Vector3 c = at(s, HALF + 12.6f), dd = at(s + 12.f, HALF + 12.6f); c.y = dd.y = -0.01f;
                r3d::flatQuad(a, c, dd, b, { 230, 250, 255, 255 });   // kopuk cizgisi
            }
        }
        if (env_ == Desert)   // uzak kayaliklar
            for (int i = 0; i < 6; ++i) {
                Vector3 c = at(player_.s + 200.f + i * 40.f, (i % 2 ? 1.f : -1.f) * (90.f + i * 12.f));
                r3d::outlineSuspended() = true;
                r3d::cube({ c.x, 9.f, c.z }, { 40.f, 18.f, 30.f }, { 215, 135, 80, 255 }, i * 0.7f);
                r3d::outlineSuspended() = false;
            }
    }
    void drawRoad(Vector3 eye) {
        (void)eye;
        float sNow = state_ == State::Park || state_ == State::Done ? RACE_LEN + 40.f : player_.s;
        float s0 = (std::max)(0.f, sNow - 40.f), s1 = (std::min)(RACE_LEN + PARK_LEN + 150.f, sNow + 300.f);
        EnvLook lk = look();
        r3d::outlineSuspended() = true;
        const float seg = 4.f;
        for (float s = std::floor(s0 / seg) * seg; s < s1; s += seg) {
            float e = s + seg;
            auto Q = [&](float d0, float d1, float y, Color col) {
                Vector3 a = at(s, d0), b = at(s, d1), c2 = at(e, d1), d2 = at(e, d0);
                a.y = b.y = c2.y = d2.y = y;
                r3d::flatQuad(a, b, c2, d2, col);
            };
            Q(-HALF, HALF, 0.f, { 70, 76, 88, 255 });                                  // asfalt
            int band = static_cast<int>(s / seg);
            if (lk.sidewalk) {
                Q(HALF, HALF + 4.f, 0.15f, band % 2 ? lk.verge : lk.verge2);         // kaldirimlar
                Q(-HALF - 4.f, -HALF, 0.15f, band % 2 ? lk.verge : lk.verge2);
                Q(HALF - 0.05f, HALF + 0.25f, 0.16f, { 245, 245, 250, 255 });      // kaldirim tasi
                Q(-HALF - 0.25f, -HALF + 0.05f, 0.16f, { 245, 245, 250, 255 });
            } else {
                Q(HALF, HALF + 3.f, -0.01f, lk.verge); Q(-HALF - 3.f, -HALF, -0.01f, lk.verge);
                Q(HALF - 0.4f, HALF - 0.2f, 0.01f, { 245, 245, 250, 255 });          // kenar cizgileri
                Q(-HALF + 0.2f, -HALF + 0.4f, 0.01f, { 245, 245, 250, 255 });
                if (band % 2) { Q(HALF, HALF + 0.6f, 0.02f, { 230, 60, 70, 255 }); Q(-HALF - 0.6f, -HALF, 0.02f, { 230, 60, 70, 255 }); }   // kerb
            }
            if (band % 3 != 2)   // kesik serit cizgileri
                for (float ld : { -1.8f, 1.8f }) Q(ld - 0.08f, ld + 0.08f, 0.01f, { 250, 250, 250, 255 });
        }
        // start ve bitis cizgisi: dama
        for (float sl : { 14.f, RACE_LEN })
            for (int i = 0; i < 14; ++i)
                for (int j = 0; j < 2; ++j) {
                    float d0 = -HALF + i * (2 * HALF / 14), d1 = d0 + 2 * HALF / 14, a0 = sl + j * 0.8f, a1 = a0 + 0.8f;
                    Vector3 p0 = at(a0, d0), p1 = at(a0, d1), p2 = at(a1, d1), p3 = at(a1, d0);
                    p0.y = p1.y = p2.y = p3.y = 0.02f;
                    r3d::flatQuad(p0, p1, p2, p3, (i + j) % 2 ? Color{ 30, 30, 36, 255 } : Color{ 250, 250, 250, 255 });
                }
        r3d::outlineSuspended() = false;
    }
    void drawStatic() {
        // Aero City girisinde buyuk karsilama tabelasi (Kenney billboard, kendi gorselimizle)
        (void)0;
    }

    // Dokulu modeli (araba) her karede isiklandirarak ciz: hareketli nesneler icin
    static void drawTex(const std::string& name, const Matrix& M, Color tint = WHITE, float spec = 0.6f) {
        const r3d::TexModel& m = r3d::texModel(name);
        Matrix N = MatrixTranspose(MatrixInvert(M));
        for (const auto& p : m.prims) {
            if (!p.tex.id) continue;
            rlCheckRenderBatchLimit(static_cast<int>(p.pos.size()));
            rlSetTexture(p.tex.id);
            rlBegin(RL_TRIANGLES);
            for (size_t i = 0; i < p.pos.size(); ++i) {
                Vector3 P = Vector3Transform(p.pos[i], M);
                const Vector3& n = p.nrm[i];
                Vector3 q = Vector3Normalize({ n.x * N.m0 + n.y * N.m4 + n.z * N.m8, n.x * N.m1 + n.y * N.m5 + n.z * N.m9, n.x * N.m2 + n.y * N.m6 + n.z * N.m10 });
                Color c = r3d::shadeColor(tint, P, q, spec);
                rlColor4ub(c.r, c.g, c.b, c.a);
                rlTexCoord2f(p.uv[i].x, p.uv[i].y);
                rlVertex3f(P.x, P.y, P.z);
            }
            rlEnd();
            rlSetTexture(0);
        }
    }
    static const char* carModel(int i) {
        static const char* m[] = { "ck_sedan", "ck_sedan-sports", "ck_hatchback-sports", "ck_suv", "ck_taxi", "ck_van", "ck_race", "ck_race-future", "ck_police", "ck_suv-luxury" };
        return m[((i % 10) + 10) % 10];
    }
    void drawCarAt(Vector3 p, float yaw, int model, Color tint = WHITE) {
        // Kenney arabalari -z'ye bakar: +PI ile on tarafi yon vektorune cevrilir
        Matrix M = MatrixMultiply(MatrixMultiply(MatrixScale(CAR_SCALE, CAR_SCALE, CAR_SCALE), MatrixRotateY(yaw + PI)), MatrixTranslate(p.x, p.y, p.z));
        drawTex(carModel(model), M, tint);
        r3d::shadow({ p.x, 0, p.z }, 1.6f, 0.3f, 0.02f);
    }
    void drawCars(Vector3 eye) {
        for (const auto& o : opp_) {
            if (o.s > RACE_LEN + 30.f || state_ == State::Park || state_ == State::Done) continue;   // parkta rakipler sahneden cikmis olur
            Vector3 p = at(o.s, o.d);
            if (Vector3Distance(p, eye) > 280.f) continue;
            drawCarAt(p, heading(o.s), o.model, o.tint);
        }
        if (!firstPerson()) {
            if (state_ == State::ToPark) drawCarAt(at(player_.s, player_.d), heading(player_.s), 7);
            else drawCarAt(pPos_, pYaw_, 7);
        }
        // park sokaginda bekleyen arabalar (hedef boslugun iki yani + birkac tane daha)
        if (player_.s > RACE_LEN - 300.f || state_ == State::Park || state_ == State::Done) {
            int i = 0;
            for (float cs : parkedCars()) drawCarAt(at(cs, slotD()), heading(cs), 3 + (i++) * 2);
            for (float cs = RACE_LEN + 25.f; cs < slotS() - 15.f; cs += 7.f) drawCarAt(at(cs, slotD()), heading(cs), 4 + static_cast<int>(cs) % 5);
            for (float cs = slotS() + 18.f; cs < RACE_LEN + PARK_LEN - 10.f; cs += 7.f) drawCarAt(at(cs, slotD()), heading(cs), 1 + static_cast<int>(cs) % 7);
        }
    }
    void drawParking() {
        // hedef bosluk: parlayan cerceve
        float pulse = 0.6f + 0.4f * std::sin(time_ * 4.f);
        float s0 = slotS() - slotLen() / 2, s1 = slotS() + slotLen() / 2, d0 = slotD() - 1.25f, d1 = slotD() + 1.25f;
        Color col = settleT_ > 0 ? Color{ 120, 255, 120, 255 } : Color{ 255, 215, 80, static_cast<unsigned char>(160 + 95 * pulse) };
        auto line = [&](float a0, float a1, float b0, float b1) {
            Vector3 p0 = at(a0, b0), p1 = at(a0, b1), p2 = at(a1, b1), p3 = at(a1, b0);
            p0.y = p1.y = p2.y = p3.y = 0.03f;
            r3d::flatQuad(p0, p1, p2, p3, col);
        };
        r3d::outlineSuspended() = true;
        line(s0, s1, d0, d0 + 0.15f); line(s0, s1, d1 - 0.15f, d1);
        line(s0, s0 + 0.15f, d0, d1); line(s1 - 0.15f, s1, d0, d1);
        r3d::outlineSuspended() = false;
    }

    // ---------------------------------------------------------------- kokpit (1. sahis)
    void drawCockpit(const Camera3D& cam, GameContext& c) {
        Vector3 f = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
        Vector3 r = Vector3Normalize(Vector3CrossProduct(f, { 0, 1, 0 }));
        Vector3 u = Vector3CrossProduct(r, f);
        auto P = [&](float x, float y, float z) { return Vector3Add(cam.position, Vector3Add(Vector3Scale(r, x), Vector3Add(Vector3Scale(u, y), Vector3Scale(f, z)))); };
        r3d::Lighting& L = r3d::light();
        Color keepFog = L.fogColor; L.fogColor.a = 0;
        rlDrawRenderBatchActive();
        rlDisableDepthTest();
        // arabanin ici: kaput, gosterge paneli, A direkleri, tavan, direksiyon
        Matrix rot = MatrixIdentity();
        rot.m0 = r.x; rot.m1 = r.y; rot.m2 = r.z; rot.m4 = u.x; rot.m5 = u.y; rot.m6 = u.z; rot.m8 = f.x; rot.m9 = f.y; rot.m10 = f.z;
        r3d::outlineSuspended() = true;
        const Color body = { 40, 170, 235, 255 }, trim = { 30, 36, 50, 255 };
        r3d::cubeRot(P(0, -0.55f, 2.2f), { 2.0f, 0.18f, 1.8f }, rot, body, 2.f);                 // kaput
        r3d::cubeRot(P(0, -0.42f, 1.1f), { 2.2f, 0.26f, 0.55f }, rot, trim, 1.2f);               // gosterge paneli
        r3d::cubeRot(P(0, -0.285f, 0.98f), { 2.2f, 0.02f, 0.25f }, rot, { 90, 200, 255, 255 }, 2.f);   // parlak serit
        r3d::cubeRot(P(-0.45f, -0.29f, 0.92f), { 0.34f, 0.12f, 0.03f }, rot, { 10, 20, 35, 255 }, 2.f); // ekran
        r3d::rod(P(-0.95f, -0.3f, 1.1f), P(-0.8f, 0.62f, 0.75f), 0.05f, body, 1.5f);            // A direkleri
        r3d::rod(P(0.95f, -0.3f, 1.1f), P(0.8f, 0.62f, 0.75f), 0.05f, body, 1.5f);
        r3d::cubeRot(P(0, 0.68f, 0.55f), { 2.0f, 0.1f, 0.6f }, rot, trim, 1.f);                  // tavan
        r3d::cubeRot(P(-1.05f, -0.45f, 0.4f), { 0.15f, 0.5f, 1.4f }, rot, { 50, 60, 80, 255 }, 1.f);   // kapilar
        r3d::cubeRot(P(1.05f, -0.45f, 0.4f), { 0.15f, 0.5f, 1.4f }, rot, { 50, 60, 80, 255 }, 1.f);
        r3d::cubeRot(P(0, 0.55f, 0.75f), { 0.3f, 0.07f, 0.02f }, rot, { 200, 220, 240, 255 }, 2.f);   // ayna
        // direksiyon: halka + gobek + kollar, ellerin acisiyla doner
        float ang = steer_ * 1.6f;
        Vector3 wc = P(0.f, -0.33f, 0.72f);
        const float R = 0.19f;
        Vector3 ax = Vector3Normalize(Vector3Add(Vector3Scale(f, -1.f), Vector3Scale(u, 0.35f)));   // sürücüye bakar
        Vector3 e2 = r, e1 = Vector3Normalize(Vector3CrossProduct(e2, ax));
        auto rim = [&](float a) { return Vector3Add(wc, Vector3Add(Vector3Scale(e2, std::cos(a - ang) * R), Vector3Scale(e1, std::sin(a - ang) * R))); };
        const int N = 28;
        for (int i = 0; i < N; ++i) r3d::rod(rim(2 * PI * i / N), rim(2 * PI * (i + 1) / N), 0.024f, { 40, 44, 56, 255 }, 1.4f);
        r3d::ball(wc, 0.05f, { 60, 180, 240, 255 }, 2.f);
        for (float a : { 0.f, PI, -PI / 2 }) r3d::rod(wc, rim(a), 0.016f, { 70, 76, 90, 255 }, 1.f);
        r3d::rod(wc, P(0, -0.42f, 1.0f), 0.03f, trim, 1.f);   // kolon
        // maskotun elleri (eldiven, aksan renginde) direksiyonun 9 ve 3 noktasinda
        if (c.body.valid) {
            for (float a : { PI, 0.f }) {
                Vector3 h = onWheel_ ? rim(a) : P(a == 0.f ? 0.3f : -0.3f, -0.6f, 0.5f);
                r3d::ball(h, 0.05f, c.accent, 1.f);
                Vector3 elbow = Vector3Add(h, Vector3Add(Vector3Scale(f, -0.4f), Vector3Add(Vector3Scale(u, -0.3f), Vector3Scale(r, a == 0.f ? 0.15f : -0.15f))));
                r3d::capsule(elbow, h, 0.04f, darkerC(c.accent));
            }
        }
        r3d::outlineSuspended() = false;
        rlDrawRenderBatchActive();
        rlEnableDepthTest();
        L.fogColor = keepFog;
    }
    static Color darkerC(Color c) { return { static_cast<unsigned char>(c.r * 0.75f), static_cast<unsigned char>(c.g * 0.75f), static_cast<unsigned char>(c.b * 0.75f), 255 }; }

    // ---------------------------------------------------------------- yayalar (Aero City)
    std::vector<Ped> peds_;
    void makePeds() {
        peds_.clear();
        if (env_ != City) return;
        std::mt19937 r(77);
        std::uniform_real_distribution<float> U(0.f, 1.f);
        for (float s = 30.f; s < RACE_LEN + PARK_LEN; s += 22.f + U(r) * 18.f) {
            Ped p;
            p.s = s; p.side = U(r) < 0.5f ? -1.f : 1.f; p.dir = U(r) < 0.5f ? -1.f : 1.f;
            p.speed = 1.0f + U(r) * 0.5f; p.phase = U(r) * 10.f; p.look = static_cast<int>(U(r) * 100);
            p.act = U(r) < 0.65f ? 0 : (U(r) < 0.5f ? 1 : 2);
            peds_.push_back(p);
        }
        // park sokaginda izleyiciler (karsi kaldirimda)
        for (int i = 0; i < 6; ++i) peds_.push_back({ slotS() - 8.f + i * 3.f, 1.f, 0.f, 0.f, i * 1.3f, i * 7, 3 });
    }
    void drawPedestrians(GameContext& c, Vector3 eye) {
        if (env_ != City) return;
        int nChars = static_cast<int>(CharacterModels::get().list().size());
        if (nChars <= 0) return;
        int drawn = 0;
        for (auto& p : peds_) {
            if (p.act == 0) { p.s += p.dir * p.speed * c.dt; }
            float d = p.side * (HALF + (p.act == 3 ? 2.6f : 1.8f));
            Vector3 pos = at(p.s, d); pos.y = 0.15f;
            if (Vector3Distance(pos, eye) > 70.f || drawn >= 10) continue;
            Vector3 toEye = Vector3Subtract(eye, pos);
            if (Vector3DotProduct(toEye, tangent(p.s)) > 6.f && firstPerson()) continue;   // arkada kalanlar cizilmez
            float yaw;
            const char* anim;
            if (p.act == 0) { yaw = heading(p.s) + (p.dir > 0 ? 0.f : PI); anim = "Walking_A"; }
            else {
                yaw = heading(p.s) + (p.side > 0 ? -PI / 2 : PI / 2);   // yola bakar
                bool near = Vector3Distance(pos, eye) < 18.f;
                anim = p.act == 3 ? (cheer_ > 0 ? "Cheering" : "Idle_A") : p.act == 2 ? "Sit_Chair_Idle" : (near ? "Waving" : "Idle_A");
            }
            CharLook lk;
            lk.character = p.look % nChars; lk.headgear = p.look % 3 != 0; lk.cape = false; lk.height = 1 + p.look % 2;
            Body3 none;
            drawCharacter3D(none, lk, time_ + p.phase, anim, pos, yaw);
            ++drawn;
        }
    }

    // ---------------------------------------------------------------- seyirciler
    std::vector<Fan> fans_;
    void drawCrowd(Vector3 eye) {
        if (!r3d::hasModel("crowd_body")) return;
        if (fans_.empty()) {
            static const Color aero[] = { { 40, 200, 240, 255 }, { 120, 220, 70, 255 }, { 90, 160, 255, 255 }, { 225, 240, 252, 255 },
                                          { 20, 190, 175, 255 }, { 150, 140, 255, 255 }, { 255, 150, 200, 255 }, { 60, 230, 160, 255 } };
            std::mt19937 r(9 + env_);
            std::uniform_real_distribution<float> U(0.f, 1.f);
            auto group = [&](float sFrom, float sTo, float side, float dist) {
                for (float s = sFrom; s < sTo; s += 1.5f)
                    for (int row = 0; row < 2; ++row)
                        if (U(r) > 0.2f) {
                            float d = side * (HALF + dist + row * 0.9f);
                            Vector3 p = at(s + U(r) * 0.6f, d);
                            float yaw = heading(s) + (side > 0 ? -PI / 2 : PI / 2) + PI / 2;
                            fans_.push_back({ p, yaw, U(r) * 6.28f, 1.05f + 0.15f * U(r) + row * 0.08f, aero[r() % 8] });
                        }
            };
            for (float side : { -1.f, 1.f }) group(2.f, 30.f, side, 3.f);                 // start
            for (float side : { -1.f, 1.f }) group(RACE_LEN - 20.f, RACE_LEN + 4.f, side, 3.f);   // bitis
            if (env_ != City) group(slotS() - 10.f, slotS() + 10.f, 1.f, 5.5f);           // park (sehirde yayalar izler)
            for (float s = 200.f; s < RACE_LEN - 100.f; s += 260.f) group(s, s + 9.f, (static_cast<int>(s) / 260) % 2 ? 1.f : -1.f, 3.f);   // yol kenari gruplari
        }
        const auto& bodyM = r3d::model("crowd_body");
        const auto& la = r3d::model("crowd_larm");
        const auto& ra = r3d::model("crowd_rarm");
        r3d::outlineSuspended() = true;
        const float t = time_, ex = std::clamp(cheer_ / 1.5f, 0.f, 1.f);
        for (auto& fn : fans_) {
            if (Vector3Distance(fn.p, eye) > 120.f) continue;
            float near = Vector3Distance(fn.p, eye) < 25.f ? 1.f : 0.f;   // araba yaklasinca coskulanir
            float e = (std::max)(ex, near * 0.7f);
            float ph = t * (e > 0 ? 9.f : 2.f) + fn.phase;
            float hop = e * std::fabs(std::sin(ph)) * 0.3f + (1 - e) * 0.02f * std::sin(ph);
            float armUp = e * (1.9f + 0.5f * std::sin(ph * 1.3f)) + (1 - e) * 0.15f;
            Matrix base = MatrixMultiply(MatrixScale(fn.size, fn.size, fn.size), MatrixMultiply(MatrixRotateY(fn.yaw), MatrixTranslate(fn.p.x, fn.p.y + hop, fn.p.z)));
            if (fn.cb.empty()) {
                Matrix rest = MatrixMultiply(MatrixScale(fn.size, fn.size, fn.size), MatrixMultiply(MatrixRotateY(fn.yaw), MatrixTranslate(fn.p.x, fn.p.y, fn.p.z)));
                fn.cb = r3d::bakeColors(bodyM, rest, fn.col, 1.f); fn.cl = r3d::bakeColors(la, rest, fn.col, 1.f); fn.cr = r3d::bakeColors(ra, rest, fn.col, 1.f);
            }
            r3d::drawPrelit(bodyM, base, fn.cb);
            for (int k = 0; k < 2; ++k) {
                float sz = k == 0 ? -0.17f : 0.17f, a = (k == 0 ? 1.f : -1.f) * armUp;
                Matrix arm = MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -0.3f, -sz), MatrixRotateX(a)), MatrixTranslate(0, 0.3f, sz));
                r3d::drawPrelit(k == 0 ? la : ra, MatrixMultiply(arm, base), k == 0 ? fn.cl : fn.cr);
            }
        }
        r3d::outlineSuspended() = false;
    }

    // ---------------------------------------------------------------- HUD
    void drawHud(GameContext& c) {
        DrawRectangleGradientV(0, 0, VW, 80, { 0, 30, 60, 150 }, { 0, 30, 60, 0 });
        text(c.fonts.light, envName(env_), 24, 12, 34, WHITE);
        text(c.fonts.bold, T("Puan ", "Score ") + std::to_string(score_), 24, 50, 22, { 255, 215, 80, 255 });
        if (state_ == State::Race || state_ == State::Countdown) {
            // sira ve ilerleme
            int pos = 1;
            for (const auto& o : opp_) if (o.s > player_.s) ++pos;
            std::string ps = std::to_string(pos) + "/" + std::to_string(OPP + 1);
            text(c.fonts.light, ps, VW - 24 - textWidth(c.fonts.light, ps, 56), 6, 56, WHITE);
            float prog = std::clamp(player_.s / RACE_LEN, 0.f, 1.f);
            DrawRectangleRounded({ VW / 2.f - 260, 26, 520, 14 }, 1.f, 8, { 255, 255, 255, 60 });
            DrawRectangleRounded({ VW / 2.f - 260, 26, 520 * prog, 14 }, 1.f, 8, { 120, 220, 255, 255 });
            for (const auto& o : opp_) DrawCircleV({ VW / 2.f - 260 + 520 * std::clamp(o.s / RACE_LEN, 0.f, 1.f), 33 }, 6, { 255, 255, 255, 200 });
            // hiz gostergesi: Aero cam daire
            Vector2 sc = { VW - 130.f, VH - 130.f };
            DrawCircleV(sc, 98, { 10, 30, 60, 150 });
            DrawRing(sc, 86, 96, 135, 405, 48, { 255, 255, 255, 50 });
            float vk = std::clamp(player_.v / (MAX_V + 9.f), 0.f, 1.f);
            DrawRing(sc, 86, 96, 135, 135 + 270 * vk, 48, boostT_ > 0 ? Color{ 255, 200, 60, 255 } : Color{ 120, 220, 255, 255 });
            std::string kmh = std::to_string(static_cast<int>(player_.v * 3.6f));
            textCenter(c.fonts.light, kmh, sc.x, sc.y - 36, 58, WHITE);
            textCenter(c.fonts.regular, "km/h", sc.x, sc.y + 22, 20, { 200, 230, 255, 255 });
            // gaz / fren gostergesi: ellerin yuksekligini gosterir
            Rectangle gb = { VW - 262.f, VH - 222.f, 22, 180 };
            DrawRectangleRounded(gb, 0.5f, 8, { 10, 30, 60, 150 });
            if (braking_) DrawRectangleRounded({ gb.x, gb.y + gb.height * (1 - brakeAmt_), gb.width, gb.height * brakeAmt_ }, 0.5f, 8, { 255, 90, 90, 255 });
            else DrawRectangleRounded({ gb.x, gb.y + gb.height * (1 - throttle_), gb.width, gb.height * throttle_ }, 0.5f, 8, { 120, 255, 140, 255 });
            textCenter(c.fonts.bold, braking_ ? T("FREN", "BRAKE") : T("GAZ", "GAS"), gb.x + 11, gb.y - 26, 18, braking_ ? Color{ 255, 120, 120, 255 } : Color{ 160, 255, 170, 255 });
            // turbo cubugu
            DrawRectangleRounded({ VW - 240.f, VH - 26.f, 220, 12 }, 1.f, 8, { 255, 255, 255, 60 });
            DrawRectangleRounded({ VW - 240.f, VH - 26.f, 220 * boost_, 12 }, 1.f, 8, boost_ >= 1.f ? Color{ 255, 200, 60, 255 } : Color{ 120, 220, 255, 200 });
        }
        if (state_ == State::Countdown) {
            int n = 3 - static_cast<int>(stateT_);
            if (n > 0) textCenterShadow(c.fonts.bold, std::to_string(n), VW / 2.f, VH * 0.28f, 120, WHITE);
        }
        if (state_ == State::Park) {
            // vites gostergesi
            Rectangle g = { 30, 110.f, 120, 140 };
            DrawRectangleRounded(g, 0.2f, 8, { 10, 30, 60, 160 });
            textCenter(c.fonts.light, "D", g.x + 34, g.y + 30, 64, reverse_ ? Color{ 255, 255, 255, 80 } : Color{ 120, 255, 140, 255 });
            textCenter(c.fonts.light, "R", g.x + 86, g.y + 30, 64, reverse_ ? Color{ 255, 120, 120, 255 } : Color{ 255, 255, 255, 80 });
            float tl = (std::max)(0.f, 90.f - parkTime_);
            std::string ts = std::to_string(static_cast<int>(tl)) + " s";
            text(c.fonts.light, ts, VW - 24 - textWidth(c.fonts.light, ts, 48), 14, 48, tl < 15 ? Color{ 255, 140, 120, 255 } : WHITE);
            // mesafe uyarisi (en yakin park etmis araba)
            float s, d, dy; parkLocal(pPos_, pYaw_, s, d, dy);
            float nearest = 99.f;
            for (float cs : parkedCars()) if (std::fabs(d - slotD()) < 2.5f) nearest = (std::min)(nearest, std::fabs(s - cs) - CAR_LEN);
            if (nearest < 2.5f) {
                Color wc = nearest < 0.6f ? Color{ 255, 80, 80, 255 } : nearest < 1.4f ? Color{ 255, 210, 60, 255 } : Color{ 120, 255, 140, 255 };
                for (int i = 0; i < 4; ++i) DrawRectangleRounded({ VW / 2.f - 90 + i * 48.f, VH - 120.f, 40, 18 }, 0.5f, 6, i < 4 - static_cast<int>(nearest / 0.65f) ? wc : Color{ 255, 255, 255, 40 });
            }
        }
        if (msgTime_ > 0) {
            float a = (std::min)(1.f, msgTime_ * 3.f), pop = 1.f + (std::max)(0.f, msgTime_ - 1.5f) * 1.5f;
            textCenterShadow(c.fonts.bold, msg_, VW / 2.f, VH * 0.2f, 54 * pop, ColorAlpha(msgColor_, a));
        }
        std::string hint;
        if (state_ == State::Countdown) hint = T("Ellerini direksiyon tutar gibi önünde tut", "Hold your hands in front like a steering wheel");
        else if (state_ == State::Race && stateT_ < 8.f) hint = T("Direksiyonu çevir · Eller yukarıda = daha çok gaz · Belde = fren · Başın üstünde = turbo", "Turn the wheel · Hands higher = more gas · At your waist = brake · Above your head = boost");
        else if (state_ == State::Park) hint = reverse_ ? T("Geri: direksiyonla yönlendir · İleri vites: sağ eli kaldır ve tut", "Reversing: steer with the wheel · Drive: raise your right hand and hold")
                                                       : T("Boşluğa gir · Geri vites: sağ elini kaldır ve tut · Dur: elleri indir", "Get into the gap · Reverse: raise your right hand and hold · Stop: lower hands");
        if (!hint.empty() && c.body.valid && !over_) textCenterShadow(c.fonts.regular, hint, VW / 2.f, VH - 56.f, 26, WHITE);
    }

    // ---------------------------------------------------------------- yardimcilar
    void bump() { shake_ = 0.35f; ++bumps_; }
    void burst(Vector3 p, Color col, int n) {
        std::uniform_real_distribution<float> u(-1, 1);
        for (int i = 0; i < n; ++i) parts_.push_back({ p, { u(rng_) * 3.f, u(rng_) * 2.f + 4.f, u(rng_) * 3.f }, 1.2f, col });
    }
    void say(const std::string& m, Color col) { msg_ = m; msgColor_ = col; msgTime_ = 1.8f; }

    int* best_ = nullptr;
    State state_ = State::Pick;
    int env_ = -1, score_ = 0, place_ = 0, bumps_ = 0, stars_ = 0;
    bool over_ = false, ready_ = false, parked_ = false;
    float time_ = 0, stateT_ = 0, msgTime_ = 0, cheer_ = 0, shake_ = 0, boost_ = 0, boostT_ = 0, raceTime_ = 0;
    Car player_;
    std::vector<Car> opp_;
    std::vector<int> finishOrder_;
    std::deque<Chunk> chunks_;
    std::vector<Part> parts_;
    std::string msg_;
    Color msgColor_ = WHITE;
    std::mt19937 rng_{ std::random_device{}() };
};
