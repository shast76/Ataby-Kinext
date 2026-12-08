// Kinext - Bowling (3D, Kinect Sports tarzi)
//  0) El secimi: ayarlardaki kontrol eli; Otomatik ise oyun basinda kaldirdigin el
//  1) Topu al: elini yana uzat (top makinesi secilen elin tarafinda)
//  2) Nisan: saga sola adim at, oyuncu seritte o yere gecer
//  3) At: topu tutan kolu geriden one, asagidan yukari savur. Savurma hizi = top hizi,
//     savururken elin yana kaymasi = topun acisi ve falsosu
//  Gercek olculer (18.3 m serit, 10 lobut), carpismali lobut fizigi ve gercek bowling puanlamasi
#pragma once
#include "games.hpp"
#include "avatar3d.hpp"
#include "fx.hpp"
#include <array>
#include <cstring>

class BowlingGame : public Game {
public:
    explicit BowlingGame(int* best) : best_(best) {}

    void reset() override {
        rolls_.clear(); frame_ = 0; rollInFrame_ = 0; over_ = false;
        for (auto& f : frameRolls_) f[0] = f[1] = f[2] = 0;
        for (int& n : rollCount_) n = 0;
        msgTime_ = 0; prevMsgT_ = 0; fx_.clear(); hist_.clear(); chooseTime_[0] = chooseTime_[1] = 0;
        cur_ = 0; overAll_ = false;
        cards_[0] = cards_[1] = Card{};
        rack(true); setState(hand_ < 0 ? State::ChooseHand : State::Pickup);
        camPos_ = { 0, 2.25f, -4.4f }; camTarget_ = { 0, 0.35f, 8.f };
    }
    int score() const override { return totalScore(); }
    bool finished() const override { return players_ == 2 ? overAll_ : over_; }
    bool supportsTwoPlayers() const override { return true; }
    void setPlayers(int n) override { players_ = n == 2 ? 2 : 1; }
    bool takesTurns() const override { return true; }
    int turnPlayer() const override { return cur_; }

    // Klavye ve test: topu al / at
    void grab(int hand) { if (state_ == State::Pickup) { holdHand_ = hand; setState(State::Hold); hist_.clear(); } }
    void chooseHand(int hand) { hand_ = hand; if (state_ == State::ChooseHand) setState(State::Pickup); }
    void release(Vector3 from, float speed, float angle, float hook) {
        if (state_ != State::Hold) return;
        ball_.p = { from.x, (std::max)(from.y, BALL_R), (std::max)(from.z, 0.05f) };
        speed = std::clamp(speed, 5.5f, 10.5f);
        ball_.v = { std::sin(angle) * speed, 0.f, std::cos(angle) * speed };
        ball_.hook = std::clamp(hook, -1.f, 1.f);
        ball_.gutter = false; ball_.spin = 0; hitPins_ = false;
        setState(State::Rolling);
    }

    // Iki kisilik: sirasi gelen oyuncunun iskeleti oyunu yonetir (sirayla atis, her karede el degisir)
    GameAction frame(GameContext& c) override {
        // sirayla: kamera tek kisiyi izler, o an sirasi gelen oyuncudur (c.body)
        return frameImpl(c);
    }
    GameAction frameImpl(GameContext& c) {
        const float dt = c.dt;
        stateTime_ += dt;
        msgTime_ = (std::max)(0.f, msgTime_ - dt);
        fx_.update(dt);
        const bool present = c.body.valid;
        avatar_ = c.avatar;
        if (c.hand != 0 && hand_ != (c.hand == 1 ? 0 : 1)) chooseHand(c.hand == 1 ? 0 : 1);   // ayarlarda sabit el
        if (c.hand == 0 && handFromSettings_) { hand_ = -1; }
        handFromSettings_ = c.hand != 0;
        if (hand_ < 0 && state_ == State::Pickup) setState(State::ChooseHand);

        // --- oyuncunun yeri (nisan): kalcanin yatay konumu ---
        if (present && (state_ == State::Pickup || state_ == State::Hold || state_ == State::ChooseHand)) {
            const float mid = 0.5f;   // sirayla oynandigi icin herkes ortada durur
            float target = std::clamp(-(c.body[HipCenter].x - mid) * 2.2f, -0.42f, 0.42f);
            playerX_ += (target - playerX_) * (std::min)(1.f, dt * 6.f);
        }
        Vector3 root = { playerX_, 0, -1.1f };
        Body3 body = present ? toWorld(c.body, root, { -1, 0, 0 }, { 0, 0, 1 }, 0.5f)
                             : idleBody3(root, { -1, 0, 0 }, { 0, 0, 1 }, c.time);

        // --- girdiler ---
        if (!over_) {
            if (state_ == State::ChooseHand) {
                if (present) detectHandChoice(c);
                if (IsKeyPressed(KEY_L)) chooseHand(0);
                if (IsKeyPressed(KEY_R) || IsKeyPressed(KEY_SPACE)) chooseHand(1);
            } else if (state_ == State::Pickup && stateTime_ > 0.4f) {
                if (present) detectGrab(c);
                if (IsKeyPressed(KEY_SPACE)) grab(hand_ < 0 ? 1 : hand_);
            } else if (state_ == State::Hold) {
                if (present && stateTime_ > 0.3f) detectSwing(c, body);
                if (IsKeyPressed(KEY_SPACE)) release(handPos(body), 8.f, 0.f, 0.f);
            }
        }
        if (state_ == State::Rolling || state_ == State::Settle) physics(dt);
        if (state_ == State::Rolling && (ball_.p.z > PIT_Z + 0.5f || stateTime_ > 7.f)) setState(State::Settle);
        if (state_ == State::Settle && stateTime_ > 1.6f) scoreRoll();
        if (state_ == State::Gag && stateTime_ > GAG_DUR) setState(State::Result);
        if (state_ == State::Result && stateTime_ > 1.5f) nextRoll();
        if (state_ == State::Gag) {   // ara animasyon tum ekrani kaplar; mesaj carpismada belirir
            gagFrame(c, stateTime_, dt);
            drawMsg(c);
            return GameAction::None;
        }

        updateCamera(dt, body);

        // ---------------- cizim ----------------
        DrawRectangleGradientV(0, 0, VW, VH, { 14, 10, 26, 255 }, { 34, 22, 48, 255 });
        bool bc = ballCam_ && (state_ == State::Rolling || state_ == State::Settle);
        Camera3D cam{ camPos_, camTarget_, { 0, 1, 0 }, bc ? 64.f : 50.f, CAMERA_PERSPECTIVE };
        auto& L = r3d::light();
        L.eye = camPos_; L.sun = Vector3Normalize({ 0.3f, 1.f, -0.6f }); L.fill = Vector3Normalize({ -0.5f, 0.6f, 0.8f });
        L.ambient = 0.52f; L.sunK = 0.6f; L.fillK = 0.25f; L.specK = 0.5f; L.shininess = 30.f;
        L.fogColor = { 20, 14, 32, 255 }; L.fogStart = 14.f; L.fogEnd = 40.f;

        r3d::beginScene(cam);
        drawAlley(c.accent, c.time);
        for (size_t i = 0; i < pins_.size(); ++i) if (!pins_[i].gone) drawPin(pins_[i], static_cast<int>(i));
        if (state_ == State::Hold) drawBallAt(handPos(body), holdRot(body), c.accent);
        if (state_ == State::Rolling || state_ == State::Settle) drawBall(c.accent);
        if (players_ == 2 && cur_ == 1) {   // 2. oyuncu farkli bir karakterle
            if (!drawCharacter3D(body, secondLook(), c.time)) drawAvatar3D(body, (c.avatar + 1) % AVATAR_COUNT, { 40, 150, 210, 255 }, camPos_);
        } else drawAvatar3D(body, c.avatar, c.accent, camPos_);
        // golgeler (opak cizimlerden sonra)
        drawAvatarShadow(body);
        for (const auto& p : pins_) if (!p.gone) r3d::shadow({ p.x, 0, p.z }, 0.09f, 0.25f);
        if ((state_ == State::Rolling || state_ == State::Settle) && !ball_.gutter) r3d::shadow({ ball_.p.x, 0, ball_.p.z }, 0.14f, 0.35f);
        r3d::endScene();

        // ---------------- arayuz ----------------
        if (!bc) drawScoreboard(c);
        std::string hint;
        if (!present && !over_) waitingForPlayer(c);
        else if (state_ == State::ChooseHand) drawHandChoice(c);
        else if (state_ == State::Pickup) hint = hand_ == 0 ? T("Topu almak için sol elini yana uzat", "Reach out with your left hand to pick up the ball")
                                     : T("Topu almak için sağ elini yana uzat", "Reach out with your right hand to pick up the ball");
        else if (state_ == State::Hold && stateTime_ < 6.f) hint = T("Kolunu geriden öne savur, topu bırak!", "Swing your arm back and forward to bowl!");
        if (!hint.empty() && !over_) {
            float w = textWidth(c.fonts.regular, hint, 30) + 60;
            DrawRectangleRounded({ VW / 2.f - w / 2, VH - 92.f, w, 56 }, 0.5f, 12, { 0, 0, 0, 150 });
            textCenter(c.fonts.regular, hint, VW / 2.f, VH - 80.f, 30, WHITE);
        }
        drawMsg(c);
        if (players_ == 2) {
            if (overAll_) {
                int a = cardTotal(0), b = cardTotal(1);
                std::string t = a == b ? T("Berabere!", "It's a tie!") : a > b ? T("1. Oyuncu kazandı!", "Player 1 wins!") : T("2. Oyuncu kazandı!", "Player 2 wins!");
                return resultScreen(c, t + "  " + std::to_string(a) + " - " + std::to_string(b), (std::max)(a, b), best_ ? *best_ : (std::max)(a, b));
            }
            return GameAction::None;
        }
        if (over_) return resultScreen(c, T("Oyun bitti!", "Game over!"), totalScore(), best_ ? *best_ : totalScore());
        return GameAction::None;
    }

private:
    enum class State { ChooseHand, Pickup, Hold, Rolling, Settle, Gag, Result };
    struct Pin { float x, z, vx = 0, vz = 0, tilt = 0, w = 0; Vector2 dir{ 0, 1 }; bool moving = false, gone = false, counted = false; };
    struct BallS { Vector3 p{}, v{}; float hook = 0, spin = 0; bool gutter = false; };
    struct Sample { float t, y, x; };

    // gercek olculer (metre)
    static constexpr float LANE_HW = 0.53f, GUTTER_W = 0.24f, HEAD_Z = 18.29f, PIT_Z = 19.3f;
    static constexpr float BALL_R = 0.109f, PIN_R = 0.06f, PIN_H = 0.381f;
    static constexpr float BALL_M = 6.5f, PIN_M = 1.5f;
    static constexpr int FRAMES = 5;
    static constexpr float ASPECT = static_cast<float>(VW) / VH;   // 0-1 koordinatlarda yatay mesafe duzeltmesi

    void setState(State s) { state_ = s; stateTime_ = 0; }

    void rack(bool full) {
        if (full) {
            int k = 0;
            for (int row = 0; row < 4; ++row)
                for (int i = 0; i <= row; ++i) pins_[k++] = { (i - row / 2.f) * 0.305f, HEAD_Z + row * 0.264f };
            return;
        }
        // ikinci atis: devrilenler toplanir, ayaktakiler yerinde kalir
        for (auto& p : pins_) {
            if (p.tilt > 0.35f || p.gone) p.gone = true;
            else { p.vx = p.vz = 0; p.tilt = 0; p.w = 0; p.moving = false; }
        }
    }

    // --- girdi algilama (0-1 aynali iskelet) ---
    void detectGrab(GameContext& c) {
        const Skeleton& b = c.body;
        float t = (std::max)(b.torso(), 0.01f);
        const Joint wr[2] = { WristLeft, WristRight }, sh[2] = { ShoulderLeft, ShoulderRight };
        for (int h = 0; h < 2; ++h) {
            if (h != hand_ || b[wr[h]].state == TrackState::NotTracked) continue;   // sadece secilen el
            float out = (b[wr[h]].x - b[sh[h]].x) * ASPECT / t * (h == 0 ? -1.f : 1.f);   // disari dogru
            float down = (b[wr[h]].y - b[sh[h]].y) / t;
            if (out > 0.85f && down < 1.0f) { grab(h); return; }
        }
    }

    // Topu tutan el kalca hizasinin altindan bel/gogus hizasina hizla kalkinca birakilir
    void detectSwing(GameContext& c, const Body3& body) {
        const Skeleton& b = c.body;
        float t = (std::max)(b.torso(), 0.01f);
        Joint wr = holdHand_ ? WristRight : WristLeft, sh = holdHand_ ? ShoulderRight : ShoulderLeft;
        if (b[wr].state == TrackState::NotTracked) return;
        float y = (b[wr].y - b[sh].y) / t, x = (b[wr].x - b[sh].x) * ASPECT / t;
        hist_.push_back({ c.time, y, x });
        while (!hist_.empty() && c.time - hist_.front().t > 1.5f) hist_.erase(hist_.begin());
        if (y > 0.5f) return;   // el henuz one/yukari gelmedi
        for (auto it = hist_.rbegin(); it != hist_.rend(); ++it) {
            if (it->y < 0.7f) continue;   // savurmanin alt noktasi (bel civari yeterli)
            float dtv = (std::max)(c.time - it->t, 0.05f);
            float up = (it->y - y) / dtv;
            if (up < 0.7f) break;   // yavas kaldirma: atis degil
            float speed = 6.2f + 4.1f * std::clamp((up - 0.7f) / 4.f, 0.f, 1.f);
            // el ekranda saga kaydiysa dunyada -x: top o yone acilanir (en fazla ~4 derece)
            float angle = std::clamp(-(x - it->x) * 0.05f, -0.07f, 0.07f);
            float hook = std::clamp(-(x - it->x) * 0.6f, -0.6f, 0.6f);
            release(handPos(body), speed, angle, hook);
            hist_.clear();
            return;
        }
    }

    // Hangi el: basin ustune kaldirilip 0.6 sn tutulan el secilir
    void detectHandChoice(GameContext& c) {
        const Skeleton& b = c.body;
        const Joint wr[2] = { WristLeft, WristRight };
        for (int h = 0; h < 2; ++h) {
            bool up = b[wr[h]].state != TrackState::NotTracked && b[wr[h]].y < b[Head].y;
            chooseTime_[h] = up ? chooseTime_[h] + c.dt : 0.f;
            if (chooseTime_[h] > 0.6f) { chooseHand(h); toastHand_ = 1.2f; return; }
        }
    }
    void drawHandChoice(GameContext& c) {
        textCenterShadow(c.fonts.light, T("Hangi elinle oynayacaksın?", "Which hand will you bowl with?"), VW / 2.f, 150, 50, WHITE);
        textCenter(c.fonts.regular, T("O elini başının üstüne kaldır", "Raise that hand above your head"), VW / 2.f, 214, 26, { 220, 220, 230, 255 });
        for (int h = 0; h < 2; ++h) {
            // ekranin solu = oyuncunun sol eli (arkadan bakiyoruz)
            Rectangle r = { h == 0 ? VW / 2.f - 330 : VW / 2.f + 30, 270, 300, 200 };
            float k = std::clamp(chooseTime_[h] / 0.6f, 0.f, 1.f);
            DrawRectangleRounded(r, 0.12f, 10, ColorAlpha(k > 0 ? c.accent : Color{ 30, 30, 40, 255 }, 0.85f));
            drawIcon(Icon::Hand, { r.x + r.width / 2, r.y + 80 }, 70, WHITE);
            textCenter(c.fonts.bold, h == 0 ? T("Sol el", "Left hand") : T("Sağ el", "Right hand"), r.x + r.width / 2, r.y + 140, 32, WHITE);
            if (k > 0) DrawRectangleRec({ r.x + 20, r.y + r.height - 16, (r.width - 40) * k, 6 }, WHITE);
        }
        textCenter(c.fonts.regular, T("Ayarlar → Kontrol eli ile sabitleyebilirsin", "You can fix it in Settings → Control hand"), VW / 2.f, 500, 20, { 190, 190, 200, 255 });
    }
    // top makinesi secilen elin tarafinda (sol el: dunyada +x, ekranin solu)
    float machineX() const { return hand_ == 0 ? LANE_HW + 0.72f : -LANE_HW - 0.72f; }

    // Tutulan topun merkezi: parmaklar deliklerde, top on kolun devaminda avucun icinde durur
    // (el topun yuzeyinde; top elden kopuk gorunmez)
    // El: cizilen karakterin eli (insan avatarinda modelin eli, 2. oyuncuda onun karakteri)
    void heldHand(const Body3& b, Vector3& pos, Vector3& fore) const {
        if (players_ == 2 && cur_ == 1) { CharLook l = secondLook(); avatarHand(b, AVATAR_HUMAN, holdHand_ ? HandRight : HandLeft, pos, fore, &l); }
        else avatarHand(b, avatar_, holdHand_ ? HandRight : HandLeft, pos, fore);
    }
    Vector3 holdDir(const Body3& b) const { Vector3 p, f; heldHand(b, p, f); return f; }
    Vector3 handPos(const Body3& b) const {
        Vector3 p, f; heldHand(b, p, f);
        return Vector3Add(p, Vector3Scale(f, BALL_R * 0.8f));
    }
    // Delikler ele baksin: model "yukari"si on kolun tersine (ele dogru) doner
    Matrix holdRot(const Body3& b) const {
        Matrix base = MatrixMultiply(MatrixRotateX(0.5f), MatrixRotateY(PI));
        Vector3 up = { 0, 1, 0 }, want = Vector3Negate(holdDir(b));
        Vector3 axis = Vector3CrossProduct(up, want);
        float s = Vector3Length(axis), cth = Vector3DotProduct(up, want);
        if (s < 1e-4f) return cth > 0 ? base : MatrixMultiply(base, MatrixRotateX(PI));
        return MatrixMultiply(base, MatrixRotate(Vector3Scale(axis, 1.f / s), std::atan2(s, cth)));
    }

    // --- fizik ---
    void physics(float dt) {
        const int steps = 4;
        float h = dt / steps;
        for (int s = 0; s < steps; ++s) { stepBall(h); stepPins(h); }
    }

    void stepBall(float h) {
        BallS& b = ball_;
        if (b.p.z > PIT_Z + 1.f) return;
        b.v.y -= 9.8f * h;
        b.p = Vector3Add(b.p, Vector3Scale(b.v, h));
        float floor = b.p.z > PIT_Z ? -1.f : (b.gutter ? BALL_R - 0.06f : BALL_R);   // cukura duser
        if (b.p.y < floor) { b.p.y = floor; if (b.v.y < 0) b.v.y = -b.v.y * 0.25f; if (b.v.y < 0.3f) b.v.y = 0; }
        if (!b.gutter) {
            if (b.p.z > 11.f && b.p.z < HEAD_Z) b.v.x += b.hook * 0.9f * h;   // kuru bolgede falso tutar
            if (std::fabs(b.p.x) > LANE_HW) {   // oluga dustu
                b.gutter = true; b.v.x = 0;
                b.p.x = std::copysign(LANE_HW + GUTTER_W * 0.5f, b.p.x);
            }
        }
        b.v.z *= std::exp(-0.03f * h);
        b.spin += std::hypot(b.v.x, b.v.z) / BALL_R * h;
        if (b.gutter) return;
        // top - lobut
        for (auto& p : pins_) {
            if (p.gone || b.p.y > PIN_H + BALL_R) continue;
            Vector2 c = pinCenter(p);
            float dx = c.x - b.p.x, dz = c.y - b.p.z, d = std::sqrt(dx * dx + dz * dz);
            if (d >= BALL_R + PIN_R || d < 1e-5f) continue;
            float nx = dx / d, nz = dz / d;
            float vr = (b.v.x - p.vx) * nx + (b.v.z - p.vz) * nz;
            if (vr <= 0) continue;
            float j = (1.f + 0.55f) * vr / (1.f / BALL_M + 1.f / PIN_M);
            b.v.x -= j / BALL_M * nx; b.v.z -= j / BALL_M * nz;
            p.vx += j / PIN_M * nx;   p.vz += j / PIN_M * nz;
            if (!hitPins_) { hitPins_ = true; shakeT_ = 0.35f; }
            float over = BALL_R + PIN_R - d;
            p.x += nx * over; p.z += nz * over;
            knock(p);
        }
    }

    Vector2 pinCenter(const Pin& p) const {
        float off = std::sin(p.tilt) * PIN_H * 0.45f;   // devrilirken govdesi o yone kayar
        return { p.x + p.dir.x * off, p.z + p.dir.y * off };
    }

    void knock(Pin& p) {
        float sp = std::hypot(p.vx, p.vz);
        if (sp > 0.25f && !p.moving) { p.dir = { p.vx / sp, p.vz / sp }; p.w = (std::max)(p.w, sp * 4.f); p.moving = true; }
    }

    void stepPins(float h) {
        for (auto& p : pins_) {
            if (p.gone) continue;
            p.x += p.vx * h; p.z += p.vz * h;
            float fr = std::exp(-(p.tilt > 1.2f ? 3.5f : 1.8f) * h);
            p.vx *= fr; p.vz *= fr;
            if (p.moving && p.tilt < PI / 2) {
                p.w += 9.8f / (PIN_H * 0.6f) * std::sin((std::max)(p.tilt, 0.05f)) * h;   // yercekimi devirmeyi hizlandirir
                p.tilt = (std::min)(PI / 2, p.tilt + p.w * h);
                if (p.tilt >= PI / 2) p.w = 0;
            }
            if (std::fabs(p.x) > LANE_HW + 0.35f || p.z > PIT_Z || p.z < HEAD_Z - 1.5f) p.gone = true;
        }
        // lobut - lobut
        for (size_t i = 0; i < pins_.size(); ++i)
            for (size_t k = i + 1; k < pins_.size(); ++k) {
                Pin &a = pins_[i], &b = pins_[k];
                if (a.gone || b.gone) continue;
                Vector2 ca = pinCenter(a), cb = pinCenter(b);
                float ra = a.tilt > 1.f ? 0.075f : PIN_R, rb = b.tilt > 1.f ? 0.075f : PIN_R;
                float dx = cb.x - ca.x, dz = cb.y - ca.y, d = std::sqrt(dx * dx + dz * dz);
                if (d >= ra + rb || d < 1e-5f) continue;
                float nx = dx / d, nz = dz / d;
                float vr = (a.vx - b.vx) * nx + (a.vz - b.vz) * nz;
                // devrilen lobutun ust kismi da carpar: donme hizi itme ekler
                float swing = (a.moving ? a.w * PIN_H * 0.5f * (a.dir.x * nx + a.dir.y * nz) : 0.f)
                            - (b.moving ? b.w * PIN_H * 0.5f * (b.dir.x * nx + b.dir.y * nz) : 0.f);
                vr += (std::max)(0.f, swing) * 0.5f;
                if (vr <= 0) continue;
                float j = (1.f + 0.7f) * vr / 2.f;
                a.vx -= j * nx; a.vz -= j * nz;
                b.vx += j * nx; b.vz += j * nz;
                float over = (ra + rb - d) * 0.5f;
                a.x -= nx * over; a.z -= nz * over; b.x += nx * over; b.z += nz * over;
                knock(a); knock(b);
            }
    }

    // --- puanlama ---
    void scoreRoll() {
        int down = 0, before = 0;
        for (const auto& p : pins_) if (!p.counted) ++before;
        for (auto& p : pins_) if (!p.counted && (p.gone || p.tilt > 0.35f)) { ++down; p.counted = true; }
        rolls_.push_back(down);
        int standing = 0;
        for (const auto& p : pins_) if (!p.counted) ++standing;
        bool last = frame_ == FRAMES - 1;
        if (standing == 0 && down == 10) say("STRIKE!", { 255, 210, 60, 255 });
        else if (standing == 0) say("SPARE!", { 110, 220, 255, 255 });
        else if (down == 0) say(ball_.gutter ? T("Oluk!", "Gutter!") : T("Iska!", "Miss!"), { 235, 235, 240, 255 });
        else say(std::to_string(down) + (down == 1 ? T(" lobut", " pin") : T(" lobut", " pins")), WHITE);
        frameRolls_[frame_][rollInFrame_] = down;
        bool frameDone;
        if (!last) frameDone = standing == 0 || rollInFrame_ == 1;
        else {   // son frame: strike/spare yapilirsa 3. atis hakki
            int a = frameRolls_[frame_][0], b = frameRolls_[frame_][1];
            if (rollInFrame_ == 0) frameDone = false;
            else if (rollInFrame_ == 1) frameDone = !(a == 10 || a + b == 10);
            else frameDone = true;
        }
        nextRack_ = frameDone || standing == 0;
        frameDone_ = frameDone;
        if (gagsOn_) {   // komik ara animasyon: gecitten gecen lobut sayisi = ayaktaki, carpilan = devrilen
            gagMsg_ = msg_; gagMsgCol_ = msgColor_; msgTime_ = 0;
            gagStart(before, down);
            setState(State::Gag);
        } else setState(State::Result);
    }
    void nextRoll() {
        if (frameDone_ && players_ == 2) {   // kare bitti: sira digerine gecer
            rollCount_[frame_] = rollInFrame_ + 1;
            ++frame_; rollInFrame_ = 0;
            if (frame_ >= FRAMES) { over_ = true; frame_ = FRAMES - 1; }
            saveCard(cur_);
            int other = cur_ ^ 1;
            if (!cards_[other].over) {
                cur_ = other; loadCard(cur_);
                if (handFromSettings_ == false) hand_ = -1;   // otomatik el: her oyuncu kendi elini secer
                say(cur_ == 0 ? T("Sıra: 1. Oyuncu", "Player 1's turn") : T("Sıra: 2. Oyuncu", "Player 2's turn"), cur_ == 0 ? Color{ 255, 215, 80, 255 } : Color{ 120, 200, 255, 255 });
            } else if (over_) {
                overAll_ = true;
                int top = (std::max)(cardTotal(0), cardTotal(1));
                if (best_ && top > *best_) *best_ = top;
                setState(State::Result);
                return;
            }
            rack(true);
            for (auto& p : pins_) p.counted = false;
            setState(hand_ < 0 ? State::ChooseHand : State::Pickup);
            return;
        }
        if (frameDone_) {
            rollCount_[frame_] = rollInFrame_ + 1;
            ++frame_; rollInFrame_ = 0;
            if (frame_ >= FRAMES) {
                over_ = true; frame_ = FRAMES - 1;
                if (best_ && totalScore() > *best_) *best_ = totalScore();
                setState(State::Result);
                return;
            }
        } else ++rollInFrame_;
        rack(nextRack_);
        if (nextRack_) for (auto& p : pins_) p.counted = false;
        setState(State::Pickup);
    }
    int rollsBefore(int f) const {
        int idx = 0;
        for (int i = 0; i < f; ++i) idx += rollCount_[i];
        return idx;
    }
    int rollsIn(int f) const {
        if (f < frame_ || over_) return rollCount_[f];
        if (f == frame_) return static_cast<int>(rolls_.size()) - rollsBefore(f);
        return 0;
    }
    // Gercek bowling puani (strike: sonraki iki atis, spare: sonraki bir atis bonus)
    int frameScore(int f, bool& known) const {
        int idx = rollsBefore(f);
        auto R = [&](int k) -> int { return k < static_cast<int>(rolls_.size()) ? rolls_[k] : -1; };
        known = true;
        int a = R(idx);
        if (a < 0 || rollsIn(f) == 0) { known = false; return 0; }
        if (f == FRAMES - 1) {
            int s = 0;
            for (int k = 0; k < rollsIn(f); ++k) s += R(idx + k);
            known = over_;
            return s;
        }
        if (a == 10) { int b = R(idx + 1), c = R(idx + 2); if (b < 0 || c < 0) known = false; return 10 + (std::max)(b, 0) + (std::max)(c, 0); }
        int b = R(idx + 1);
        if (b < 0) { known = false; return a; }
        if (a + b == 10) { int c = R(idx + 2); if (c < 0) known = false; return 10 + (std::max)(c, 0); }
        return a + b;
    }
    int totalScore() const {
        int s = 0;
        for (int f = 0; f < FRAMES; ++f) { bool k; s += frameScore(f, k); }
        return s;
    }
    void say(const std::string& m, Color col) { msg_ = m; msgColor_ = col; msgTime_ = 1.6f; }

    // Buyuk mesaj + kutlama: STRIKE'ta konfeti patlamasi, flas ve donen isik huzmeleri; SPARE'de mavi konfeti
    void drawMsg(GameContext& c) {
        const bool strike = msg_ == "STRIKE!", spare = msg_ == "SPARE!";
        if (msgTime_ > 0 && prevMsgT_ <= 0) {   // mesaj yeni belirdi
            if (strike) {
                fx_.flash(WHITE, 0.55f, 0.3f);
                fx_.confettiBurst({ VW * 0.2f, VH + 10.f }, 70);
                fx_.confettiBurst({ VW * 0.8f, VH + 10.f }, 70);
                fx_.confetti(90);
                fx_.ring({ VW / 2.f, VH * 0.36f + 48 }, { 255, 210, 60, 255 }, 360.f, 0.5f);
            } else if (spare) {
                static const Color blue[] = { { 110, 220, 255, 255 }, { 60, 150, 255, 255 }, { 255, 255, 255, 255 } };
                fx_.confetti(80, blue, 3);
                fx_.ring({ VW / 2.f, VH * 0.36f + 48 }, { 110, 220, 255, 255 }, 300.f, 0.45f);
            }
        }
        prevMsgT_ = msgTime_;
        if (msgTime_ > 0) {
            float a = (std::min)(1.f, msgTime_ * 3.f), pop = 1.f + (std::max)(0.f, msgTime_ - 1.25f) * 1.5f;
            if (strike || spare) fx::rays({ VW / 2.f, VH * 0.36f + 48 }, c.time, msgColor_, a);
            textCenterShadow(c.fonts.bold, msg_, VW / 2.f, VH * 0.36f, 96 * pop, ColorAlpha(msgColor_, a));
        }
        fx_.draw(c.fonts);
    }
    fx::Layer fx_;
    float prevMsgT_ = 0;

    // --- kamera: atista topu takip eder ---
    // --- Komik ara animasyon: "Yaya gecidi" ---
    // Lobutlar pistin ortasindaki yaya gecidinden zip zip ziplayarak karsiya gecer; top gozunden kamera
    // gelir ve topu onlara carpar. Ilk ikisi havaya ucar, ucuncusu donup bakar ve panikle kacar.
    struct GagPin { float x, y = 0, z, vx = 0, vy = 0, vz = 0, spin = 0, spinV = 0; bool hit = false, scared = false; float phase = 0, runDir = 1; };
    std::vector<GagPin> gag_;
    Vector3 gagBall_{};
    float gagSpin_ = 0;
    int gagHits_ = 0;
    bool gagImpact_ = false;
    std::string gagMsg_; Color gagMsgCol_ = WHITE;
    static constexpr float GAG_Z = HEAD_Z - 4.f, GAG_DUR = 4.4f, GAG_BV = 6.2f, GAG_WALK = 0.5f, GAG_START = 0.4f;
    // total: atistan once ayakta duran lobut sayisi (gecitten gecenler), hits: devrilen (topun carptiklari)
    void gagStart(int total, int hits) {
        gag_.clear();
        total = std::clamp(total, 1, 10); gagHits_ = std::clamp(hits, 0, total); gagImpact_ = false;
        const float tImpact = (GAG_Z + 0.2f - 0.5f) / GAG_BV;
        const float travel = GAG_WALK * (tImpact - GAG_START);
        int cols = (std::min)(total, 4);
        float width = (cols - 1) * 0.17f;
        for (int i = 0; i < total; ++i) {
            int row = i / 4, col = i % 4;
            GagPin p;
            p.x = travel - width / 2 + col * 0.17f + (row % 2) * 0.085f;   // carpisma aninda grup topun onunde
            p.z = GAG_Z + 0.2f + row * 0.2f;
            p.phase = i * 0.7f;
            gag_.push_back(p);
        }
        gagBall_ = { 0.f, BALL_R, 0.5f }; gagSpin_ = 0;
    }
    void gagFrame(GameContext& c, float t, float dt) {
        if (gagBall_.z < PIT_Z + 1.f) { gagBall_.z += GAG_BV * dt; gagSpin_ += GAG_BV / BALL_R * dt; }
        // 0 lobut: top gelirken hepsi panikle kenara kacar; diger durumlarda topun en yakinindakiler ucar
        if (gagHits_ == 0 && !gagImpact_ && gagBall_.z > GAG_Z - 2.4f) {
            gagImpact_ = true;
            for (auto& p : gag_) { p.scared = true; p.runDir = p.x >= 0.12f ? 1.f : -1.f; }
            if (!gagMsg_.empty()) say(gagMsg_, gagMsgCol_);
        }
        if (gagHits_ > 0 && !gagImpact_ && gagBall_.z > GAG_Z + 0.2f - 0.22f) {
            gagImpact_ = true;
            std::vector<int> idx(gag_.size());
            for (size_t i = 0; i < idx.size(); ++i) idx[i] = static_cast<int>(i);
            std::sort(idx.begin(), idx.end(), [&](int a, int b) {
                return std::hypot(gag_[a].x - gagBall_.x, gag_[a].z - gagBall_.z) < std::hypot(gag_[b].x - gagBall_.x, gag_[b].z - gagBall_.z); });
            for (size_t k = 0; k < idx.size(); ++k) {
                GagPin& p = gag_[idx[k]];
                if (static_cast<int>(k) < gagHits_) {
                    float side = p.x - gagBall_.x; side = std::fabs(side) < 0.02f ? (k % 2 ? 1.f : -1.f) * 0.05f : side;
                    p.hit = true; p.vx = side * 9.f + (side >= 0 ? 0.5f : -0.5f); p.vy = 2.6f + (k % 3) * 0.8f; p.vz = 1.6f + (k % 4) * 0.5f;
                    p.spinV = (side >= 0 ? -1.f : 1.f) * (10.f + k * 2.f);
                } else { p.scared = true; p.runDir = p.x >= gagBall_.x ? 1.f : -1.f; }
            }
            shakeT_ = 0.25f + 0.025f * gagHits_;
            if (!gagMsg_.empty()) say(gagMsg_, gagMsgCol_);
        }
        for (auto& p : gag_) {
            if (p.hit) {   // havada savrulma, yere sekme
                p.vy -= 9.8f * dt; p.x += p.vx * dt; p.y += p.vy * dt; p.z += p.vz * dt; p.spin += p.spinV * dt;
                if (p.y < 0) { p.y = 0; p.vy = -p.vy * 0.35f; p.vx *= 0.6f; p.vz *= 0.6f; p.spinV *= 0.5f; }
                continue;
            }
            if (t < GAG_START) continue;
            if (p.scared) p.x += p.runDir * 1.7f * dt;   // panikle kacis
            else p.x -= GAG_WALK * dt;
            float hop = std::fabs(std::sin((t - GAG_START) * (p.scared ? 16.f : 7.f) + p.phase));
            p.y = hop * (p.scared ? 0.06f : 0.11f);
        }
        // kamera: top gozunden, gecide yaklasinca durup izler
        const float stopZ = GAG_Z - 0.9f;
        float z = (std::min)(gagBall_.z, stopZ);
        float k = std::clamp((gagBall_.z - (stopZ - 1.5f)) / 1.5f, 0.f, 1.f);
        Vector3 pos = { 0, 0.33f + k * 0.1f, z - 0.42f - k * 0.2f }, tgt = { 0, 0.12f, z + 4.f };
        if (shakeT_ > 0) { shakeT_ -= dt; float a = shakeT_ * 0.06f; pos.x += std::sin(t * 90.f) * a; pos.y += std::cos(t * 77.f) * a; }
        camPos_ = pos; camTarget_ = tgt;

        DrawRectangleGradientV(0, 0, VW, VH, { 14, 10, 26, 255 }, { 34, 22, 48, 255 });
        Camera3D cam{ camPos_, camTarget_, { 0, 1, 0 }, 64.f - k * 24.f, CAMERA_PERSPECTIVE };   // yaklasinca yakin cekim
        auto& L = r3d::light();
        L.eye = camPos_; L.sun = Vector3Normalize({ 0.3f, 1.f, -0.6f }); L.fill = Vector3Normalize({ -0.5f, 0.6f, 0.8f });
        L.ambient = 0.52f; L.sunK = 0.6f; L.fillK = 0.25f; L.specK = 0.5f; L.shininess = 30.f;
        L.fogColor = { 20, 14, 32, 255 }; L.fogStart = 14.f; L.fogEnd = 40.f;
        r3d::beginScene(cam);
        State keep = state_; state_ = State::Rolling;
        drawAlley(c.accent, c.time);
        state_ = keep;
        // yaya gecidi seritleri (pistin enine) ve iki yanda kucuk trafik isiklari
        for (int i = 0; i < 6; ++i) {
            float z0 = GAG_Z + i * 0.14f;
            r3d::flatQuad({ -LANE_HW, 0.003f, z0 }, { LANE_HW, 0.003f, z0 }, { LANE_HW, 0.003f, z0 + 0.07f }, { -LANE_HW, 0.003f, z0 + 0.07f }, { 250, 250, 250, 255 });
        }
        for (float sx : { -1.f, 1.f }) {
            Vector3 b = { sx * (LANE_HW + GUTTER_W + 0.06f), 0.f, GAG_Z + 0.35f };
            r3d::rod(b, { b.x, 0.55f, b.z }, 0.012f, { 60, 60, 70, 255 });
            r3d::cube({ b.x, 0.62f, b.z }, { 0.07f, 0.16f, 0.06f }, { 30, 30, 36, 255 });
            bool walk = !gagImpact_;
            r3d::ballLo({ b.x, 0.66f, b.z - 0.032f }, 0.022f, walk ? Color{ 60, 60, 60, 255 } : Color{ 240, 40, 40, 255 });
            r3d::ballLo({ b.x, 0.58f, b.z - 0.032f }, 0.022f, walk ? Color{ 60, 230, 90, 255 } : Color{ 60, 60, 60, 255 });
        }
        for (const auto& p : gag_) {
            float squash = p.hit ? 1.f : 1.f - 0.12f * (1.f - p.y / 0.11f);   // yere degince basik
            Matrix rot = p.hit ? MatrixRotateZ(p.spin) : MatrixRotateZ(std::sin(t * (p.scared ? 16.f : 7.f) + p.phase) * (p.scared ? 0.3f : 0.18f));   // yururken yalpalama
            r3d::draw(pinMesh(), r3d::trs({ p.x, p.y, p.z }, { 1.f / std::sqrt(squash), squash, 1.f / std::sqrt(squash) }, rot), { 248, 248, 246, 255 }, 0.8f, { 210, 30, 40, 255 });
            // gozler: kameraya bakan iki kucuk nokta (karikatur)
            if (!p.hit) {
                Vector3 h = Vector3Transform({ 0, 0.33f * squash, -0.028f }, rot);
                r3d::ballLo({ p.x + h.x - 0.011f, p.y + h.y, p.z + h.z }, 0.008f, { 20, 20, 24, 255 });
                r3d::ballLo({ p.x + h.x + 0.011f, p.y + h.y, p.z + h.z }, 0.008f, { 20, 20, 24, 255 });
            }
        }
        if (gagBall_.z < PIT_Z + 1.f) drawBallAt(gagBall_, MatrixRotateX(gagSpin_), c.accent);
        for (const auto& p : gag_) r3d::shadow({ p.x, 0, p.z }, 0.07f, 0.25f);
        r3d::shadow({ gagBall_.x, 0, gagBall_.z }, 0.14f, 0.35f);
        r3d::endScene();
        (void)t;
    }

    // Top kamerasi (storyboard: "top gozunden"): kamera topun hemen arkasindan, alcaktan pist boyunca
    // topla birlikte gider; lobutlara yaklasinca durur, carpismayi ve dagilan lobutlari izler.
    bool ballCam_ = false;
    void updateBallCam(float dt) {
        const float stopZ = HEAD_Z - 0.75f;
        float z = (std::min)(ball_.p.z, stopZ);
        float x = ball_.gutter ? ball_.p.x * 0.6f : ball_.p.x;
        float t = std::clamp((ball_.p.z - (stopZ - 2.f)) / 2.f, 0.f, 1.f);   // sona dogru biraz yukselip geri cekilir
        Vector3 pos = { x, 0.33f + t * 0.12f, z - 0.42f - t * 0.15f };
        Vector3 tgt = { x * 0.6f, 0.1f + t * 0.1f, z + 4.f };
        if (shakeT_ > 0) {   // carpismada kisa sarsinti
            shakeT_ -= dt;
            float a = shakeT_ * 0.06f;
            pos.x += std::sin(stateTime_ * 90.f) * a; pos.y += std::cos(stateTime_ * 77.f) * a;
        }
        camPos_ = pos; camTarget_ = tgt;
    }
    float shakeT_ = 0;
    bool hitPins_ = false;
    bool gagsOn_ = true;   // atis sonrasi komik animasyonlar
    void updateCamera(float dt, const Body3& body) {
        if (ballCam_ && (state_ == State::Rolling || state_ == State::Settle)) { updateBallCam(dt); return; }
        Vector3 pos, tgt;
        if (state_ == State::Rolling || state_ == State::Settle || (state_ == State::Result && !over_)) {
            float z = std::clamp(ball_.p.z, 0.f, HEAD_Z - 3.2f);
            if (state_ != State::Rolling) z = HEAD_Z - 3.2f;
            pos = { ball_.p.x * 0.35f, 1.15f, z - 2.6f };
            tgt = { 0, 0.25f, z + 5.f };
        } else {
            float hx = body.valid ? body[HipCenter].x : playerX_;
            // omuz ustu kamera: topu tutan elin karsi tarafindan, oyuncu seridi kapatmasin
            float side = hand_ == 0 ? 0.75f : -0.75f;
            pos = { hx * 0.6f + side, 2.35f, -4.6f };
            tgt = { hx * 0.25f - side * 0.15f, 0.3f, 8.f };
        }
        float k = (std::min)(1.f, dt * (state_ == State::Rolling ? 5.f : 2.5f));
        camPos_ = Vector3Lerp(camPos_, pos, k);
        camTarget_ = Vector3Lerp(camTarget_, tgt, k);
    }

    // --- cizim ---
    static Color ballColor(Color a) { return { static_cast<unsigned char>(a.r * 0.75f), static_cast<unsigned char>(a.g * 0.75f), static_cast<unsigned char>(a.b * 0.75f), 255 }; }

    // Top: hazir model (yumusatilmis, delikli) varsa o, yoksa kure + delikler
    static void drawBallAt(Vector3 p, Matrix rot, Color accent) {
        const Color dark = { 18, 18, 24, 255 };
        if (r3d::hasModel("bowling_ball")) {
            r3d::draw(r3d::model("bowling_ball"), r3d::trs(p, { BALL_R, BALL_R, BALL_R }, rot), ballColor(accent), 1.f, dark);
            return;
        }
        r3d::draw(r3d::sphere(), r3d::trs(p, { BALL_R, BALL_R, BALL_R }, rot), ballColor(accent), 1.f);
        for (int i = 0; i < 3; ++i) {   // parmak delikleri donerken gorunur
            Vector3 o = Vector3Transform({ (i - 1) * 0.3f, 0.75f, 0.55f + (i == 1 ? 0.12f : 0.f) }, rot);
            r3d::ballLo(Vector3Add(p, Vector3Scale(Vector3Normalize(o), BALL_R * 0.97f)), BALL_R * 0.13f, dark);
        }
    }
    void drawBall(Color accent) {
        Matrix rot = MatrixMultiply(MatrixRotateX(ball_.spin), MatrixRotateY(std::atan2(ball_.v.x, ball_.v.z)));
        drawBallAt(ball_.p, rot, accent);
    }

    static const r3d::Mesh3& pinMesh() {
        if (r3d::hasModel("bowling_pin")) return r3d::model("bowling_pin");
        static r3d::Mesh3 m = r3d::makeLathe({ { 0.0f, 0.f }, { 0.026f, 0.f }, { 0.04f, 0.02f }, { 0.055f, 0.07f }, { 0.0605f, 0.115f },
            { 0.057f, 0.15f }, { 0.046f, 0.19f }, { 0.031f, 0.23f }, { 0.023f, 0.26f }, { 0.024f, 0.28f }, { 0.031f, 0.315f },
            { 0.032f, 0.34f }, { 0.026f, 0.365f }, { 0.012f, 0.379f }, { 0.f, 0.381f } }, 18,
            [](float y) { return (y > 0.223f && y < 0.243f) || (y > 0.25f && y < 0.262f); });
        return m;
    }
    // Lobutlar: duran lobutun isigi onbellekten gelir (30 lobut x 4.700 kose her karede hesaplanmasin)
    void drawPin(const Pin& p, int slot = -1) const {
        Matrix rot = MatrixIdentity();
        if (p.tilt > 0.001f) rot = MatrixRotate(Vector3Normalize({ p.dir.y, 0, -p.dir.x }), p.tilt);
        Matrix M = r3d::trs({ p.x, 0, p.z }, { 1, 1, 1 }, rot);
        static r3d::Baked cache[32];
        if (slot >= 0 && slot < 32 && p.tilt <= 0.001f) r3d::drawStatic(pinMesh(), M, { 248, 248, 246, 255 }, 0.8f, cache[slot], { 210, 30, 40, 255 });
        else r3d::draw(pinMesh(), M, { 248, 248, 246, 255 }, 0.8f, { 210, 30, 40, 255 });
    }

    // Pistlerin iki yaninda oturma alani ve bufe (Kenney Furniture Kit, CC0)
    static void drawLounge() {
        struct Item { const char* name; float x, z, yaw; };
        static const Item items[] = {
            { "loungeSofa", -4.6f, 3.0f, PI / 2 }, { "tableCoffee", -3.75f, 3.0f, PI / 2 }, { "loungeChair", -3.6f, 1.4f, PI },
            { "loungeChair", -3.6f, 4.6f, 0 }, { "pottedPlant", -4.9f, 0.8f, 0 }, { "lampRoundFloor", -4.9f, 5.2f, 0 },
            { "televisionModern", -5.8f, 3.0f, PI / 2 }, { "speaker", -4.8f, 8.f, 0 }, { "pottedPlant", -4.4f, 10.f, 0 },
            { "kitchenBar", 4.9f, 2.0f, -PI / 2 }, { "kitchenBar", 4.9f, 2.9f, -PI / 2 }, { "kitchenBar", 4.9f, 3.8f, -PI / 2 },
            { "kitchenBarEnd", 4.9f, 4.35f, -PI / 2 }, { "stoolBar", 4.1f, 2.0f, PI / 2 }, { "stoolBar", 4.1f, 2.9f, PI / 2 },
            { "stoolBar", 4.1f, 3.8f, PI / 2 }, { "trashcan", 4.6f, 0.9f, 0 }, { "pottedPlant", 4.7f, 5.4f, 0 },
            { "speaker", 4.8f, 8.f, 0 }, { "lampRoundFloor", 4.6f, 10.f, 0 },
        };
        static r3d::Baked cache[sizeof(items) / sizeof(items[0])];
        for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); ++i)
            r3d::drawStatic(r3d::model(items[i].name), r3d::trs({ items[i].x, -0.08f, items[i].z }, { 1, 1, 1 }, MatrixRotateY(items[i].yaw)), WHITE, 0.3f, cache[i]);
    }

    void drawAlley(Color accent, float time) {
        r3d::ground(-6.f, -6.f, 6.f, PIT_Z + 1.f, -0.08f, { 30, 24, 40, 255 });   // salon zemini
        for (int lane = -1; lane <= 1; ++lane) {   // yan seritler derinlik hissi verir
            float ox = lane * 2.1f;
            for (int i = 0; i < 10; ++i) {   // tahta serit
                float x0 = ox - LANE_HW + i * (2 * LANE_HW / 10), x1 = x0 + 2 * LANE_HW / 10;
                Color w = (i % 2) ? Color{ 222, 176, 118, 255 } : Color{ 206, 160, 104, 255 };
                r3d::ground(x0, -0.2f, x1, PIT_Z - 0.4f, 0.f, w, 0.9f);
            }
            r3d::ground(ox - LANE_HW - 0.04f, -4.8f, ox + LANE_HW + 0.04f, -0.2f, 0.f, { 196, 150, 98, 255 }, 0.5f);   // yaklasma alani
            for (float s : { -1.f, 1.f }) {   // oluklar ve ayiricilar
                float gx0 = s < 0 ? ox - LANE_HW - GUTTER_W : ox + LANE_HW, gx1 = gx0 + GUTTER_W;
                r3d::ground(gx0, -0.2f, gx1, PIT_Z, -0.06f, { 70, 72, 84, 255 }, 0.6f);
                r3d::cube({ ox + s * (LANE_HW + GUTTER_W + 0.06f), 0.05f, (PIT_Z - 4.8f) / 2 }, { 0.12f, 0.12f, PIT_Z + 4.8f }, { 44, 40, 60, 255 }, 0, 0.6f);
            }
            if (lane != 0)
                for (int row = 0; row < 4; ++row)
                    for (int i = 0; i <= row; ++i) drawPin(Pin{ ox + (i - row / 2.f) * 0.305f, HEAD_Z + row * 0.264f }, 10 + (lane > 0 ? 10 : 0) + row * (row + 1) / 2 + i);
        }
        // atis cizgisi, nisan oklari ve noktalari
        r3d::flatQuad({ -LANE_HW, 0.002f, -0.02f }, { LANE_HW, 0.002f, -0.02f }, { LANE_HW, 0.002f, 0.02f }, { -LANE_HW, 0.002f, 0.02f }, { 30, 30, 40, 255 });
        for (int i = -3; i <= 3; ++i) {
            float x = i * 0.13f, z = 4.6f + std::abs(i) * 0.3f;
            r3d::flatQuad({ x, 0.002f, z + 0.25f }, { x - 0.03f, 0.002f, z }, { x + 0.03f, 0.002f, z }, { x, 0.002f, z + 0.25f }, { 120, 64, 36, 255 });
            r3d::flatQuad({ x - 0.015f, 0.002f, 2.f }, { x + 0.015f, 0.002f, 2.f }, { x + 0.015f, 0.002f, 2.03f }, { x - 0.015f, 0.002f, 2.03f }, { 120, 64, 36, 255 });
        }
        // nisan izi: topu tutarken oyuncunun onunden duz bir isik
        if (state_ == State::Hold)
            for (float z = 0.4f; z < 12.f; z += 0.5f) {
                float a = (1.f - z / 12.f) * (0.5f + 0.5f * std::sin(time * 6.f - z));
                r3d::flatQuad({ playerX_ - 0.03f, 0.003f, z }, { playerX_ + 0.03f, 0.003f, z }, { playerX_ + 0.03f, 0.003f, z + 0.2f }, { playerX_ - 0.03f, 0.003f, z + 0.2f }, ColorAlpha(accent, a));
            }
        // lobut alani: arka duvar, ust perde ve neon serit
        r3d::cube({ 0, 0.6f, PIT_Z + 0.6f }, { 8.f, 1.4f, 0.2f }, { 22, 18, 32, 255 });
        r3d::cube({ 0, 1.15f, HEAD_Z - 0.6f }, { 8.f, 0.5f, 0.3f }, { 34, 28, 48, 255 }, 0, 0.4f);
        r3d::rod({ -4.f, 0.88f, HEAD_Z - 0.76f }, { 4.f, 0.88f, HEAD_Z - 0.76f }, 0.025f, accent);
        drawLounge();
        // top makinesi (ekranin sag tarafinda) ve uzerinde bekleyen top
        r3d::cube({ machineX(), 0.38f, -1.5f }, { 0.42f, 0.76f, 0.9f }, { 52, 48, 70, 255 }, 0, 0.6f);
        r3d::cube({ machineX(), 0.78f, -1.5f }, { 0.36f, 0.06f, 0.8f }, accent, 0, 0.8f);
        if (state_ == State::Pickup || state_ == State::ChooseHand) drawBallAt({ machineX(), 0.81f + BALL_R, -1.5f }, MatrixMultiply(MatrixRotateX(0.5f), MatrixRotateY(PI)), accent);
    }

    void drawScoreboard(GameContext& c) {
        if (players_ != 2) { drawScoreRow(c, 14, ""); return; }
        // iki satir: her oyuncunun karti sirayla yuklenip cizilir
        saveCard(cur_);
        for (int p = 0; p < 2; ++p) {
            loadCard(p);
            bool active = p == cur_ && !overAll_;
            drawScoreRow(c, 10 + p * 90.f, p == 0 ? "1" : "2", active);
        }
        loadCard(cur_);
    }
    void drawScoreRow(GameContext& c, float y, const std::string& label, bool active = true) {
        const float bw = 92, bh = 70, x0 = VW / 2.f - (FRAMES * bw) / 2.f - 60.f;
        if (!label.empty()) {
            DrawRectangleRounded({ x0 - 70, y - 8, 52, bh + 16 }, 0.3f, 8, active ? ColorAlpha(label == "1" ? c.accent : Color{ 40, 150, 210, 255 }, 0.95f) : Color{ 0, 0, 0, 160 });
            textCenter(c.fonts.bold, label, x0 - 44, y + 12, 40, WHITE);
        }
        DrawRectangleRounded({ x0 - 12, y - 8, FRAMES * bw + 160.f, bh + 16 }, 0.2f, 8, { 0, 0, 0, 160 });
        int running = 0;
        for (int f = 0; f < FRAMES; ++f) {
            Rectangle r = { x0 + f * bw, y, bw - 6, bh };
            bool cur = f == frame_ && !over_ && active;
            DrawRectangleRec(r, cur ? ColorAlpha(c.accent, 0.9f) : Color{ 40, 40, 52, 230 });
            text(c.fonts.regular, std::to_string(f + 1), r.x + 5, r.y + 2, 14, { 200, 200, 210, 255 });
            int idx = rollsBefore(f), n = rollsIn(f);
            std::string marks;
            for (int k = 0; k < n; ++k) {
                int v = rolls_[idx + k];
                bool spare = false;
                if (k > 0) {
                    int prev = rolls_[idx + k - 1];
                    bool prevFresh = k == 1 ? prev != 10 : (rolls_[idx] == 10 && prev != 10);   // onceki atis yeni dizilmis bir setin ilki miydi
                    spare = prevFresh && prev + v == 10;
                }
                marks += spare ? "/" : v == 10 ? "X" : v == 0 ? "-" : std::to_string(v);
                marks += " ";
            }
            text(c.fonts.bold, marks, r.x + 18, r.y + 4, 22, WHITE);
            bool known;
            int fs = frameScore(f, known);
            running += fs;
            if (n > 0 && known) textCenter(c.fonts.bold, std::to_string(running), r.x + r.width / 2, r.y + 34, 28, { 255, 215, 80, 255 });
        }
        text(c.fonts.light, std::to_string(totalScore()), x0 + FRAMES * bw + 16, y + 6, 54, WHITE);
    }

    // --- iki kisilik: oyuncu basina skor karti ---
    struct Card { std::vector<int> rolls; int frameRolls[FRAMES][3] = {}; int rollCount[FRAMES] = {}; int frame = 0, rollInFrame = 0; bool over = false; };
    void saveCard(int p) {
        Card& k = cards_[p];
        k.rolls = rolls_; std::memcpy(k.frameRolls, frameRolls_, sizeof(frameRolls_)); std::memcpy(k.rollCount, rollCount_, sizeof(rollCount_));
        k.frame = frame_; k.rollInFrame = rollInFrame_; k.over = over_;
    }
    void loadCard(int p) {
        const Card& k = cards_[p];
        rolls_ = k.rolls; std::memcpy(frameRolls_, k.frameRolls, sizeof(frameRolls_)); std::memcpy(rollCount_, k.rollCount, sizeof(rollCount_));
        frame_ = k.frame; rollInFrame_ = k.rollInFrame; over_ = k.over;
    }
    int cardTotal(int p) {
        saveCard(cur_);
        loadCard(p); int t = totalScore();
        loadCard(cur_);
        return t;
    }
    static CharLook secondLook() {
        CharLook l = playerCharLook();
        l.character = (l.character + 3) % static_cast<int>(CharacterModels::list().size());
        return l;
    }
    Card cards_[2];
    int players_ = 1, cur_ = 0;
    bool overAll_ = false;

    int* best_;
    std::array<Pin, 10> pins_{};
    BallS ball_;
    std::vector<int> rolls_;
    int frameRolls_[FRAMES][3] = {};
    int rollCount_[FRAMES] = {};
    std::vector<Sample> hist_;
    State state_ = State::Pickup;
    Vector3 camPos_{}, camTarget_{};
    float stateTime_ = 0, msgTime_ = 0, playerX_ = 0;
    int frame_ = 0, rollInFrame_ = 0, holdHand_ = 1, hand_ = -1;   // hand_: -1 secilmedi, 0 sol, 1 sag
    float chooseTime_[2] = {}, toastHand_ = 0;
    bool handFromSettings_ = false;
    int avatar_ = AVATAR_HUMAN;
    bool over_ = false, nextRack_ = true, frameDone_ = false;
    std::string msg_;
    Color msgColor_ = WHITE;
};
