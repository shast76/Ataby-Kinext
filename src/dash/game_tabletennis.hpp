// Kinext - Masa Tenisi (3D, Kinect Sports tarzi)
// Kamera oyuncunun arkasinda, oyuncu yari saydam. Raketi tutan elin raketi yonetir:
//  - Top sana gelince raketi topun onune getir; savurursan daha hizli ve acili doner.
//  - Elin yana dogru savrulursa top o yone gider, yukaridan asagi hizli vurus = smac.
//  - Saga sola adim atinca masanin onunde yer degistirirsin.
// Servis her 2 sayida bir el degistirir. 7 sayi alan (2 fark) kazanir.
// Masa, raket ve top: kullanicinin verdigi model paketi. Seyirciler: "Frutiger Aero Avatar"
// (NeoStraatos, CC BY 4.0) modelinin sadelestirilmis hali.
#pragma once
#include "games.hpp"
#include "avatar3d.hpp"
#include <deque>

class TableTennisGame : public Game {
public:
    explicit TableTennisGame(int* best) : best_(best) {}

    void reset() override {
        me_ = 0; opp_ = 0; over_ = false; won_ = false; msgTime_ = 0; cheer_ = 0;
        server_ = 0; servesLeft_ = 2; rally_ = 0; hist_.clear();
        playerX_ = 0; oppX_ = 0; oppHandOff_ = 0.45f; oppSwing_ = 0; hist2_.clear();
        camPos_ = { 0, 2.2f, -3.45f }; camTarget_ = { 0, 0.7f, 1.6f };
        cam2Pos_ = { 0, 2.35f, 3.95f }; cam2Target_ = { 0, 0.7f, -1.3f };
        newPoint();
    }
    int score() const override { return me_; }
    bool finished() const override { return over_; }
    bool supportsTwoPlayers() const override { return true; }
    void setPlayers(int n) override { players_ = n == 2 ? 2 : 1; }
    bool hasLevels() const override { return true; }
    void setLevel(int l) override { level_ = std::clamp(l, 0, 2); }   // 0 kolay, 1 orta, 2 zor

    GameAction frame(GameContext& c) override {
        const float dt = c.dt;
        stateTime_ += dt;
        msgTime_ = (std::max)(0.f, msgTime_ - dt);
        cheer_ = (std::max)(0.f, cheer_ - dt);
        oppSwing_ = (std::max)(0.f, oppSwing_ - dt * 3.f);
        crowdTime_ += dt;

        // raket eli: ayarlarda secili el, Otomatik ise sag el
        hand_ = c.hand == 1 ? 0 : 1;

        // oyuncunun yeri: kalcanin yatay konumu masanin genisligine yayilir
        const bool two = players_ == 2 && c.body2;
        const bool present = c.body.valid && (!two || c.body2->valid);
        if (c.body.valid) {
            float target = std::clamp(-(c.body[HipCenter].x - (two ? 0.33f : 0.5f)) * 2.6f, -1.1f, 1.1f);
            playerX_ += (target - playerX_) * (std::min)(1.f, dt * 8.f);
        }
        Vector3 root = { playerX_, 0, PLAYER_Z };
        Body3 body = present ? toWorld(c.body, root, { -1, 0, 0 }, { 0, 0, 1 }, 0.52f)
                             : idleBody3(root, { -1, 0, 0 }, { 0, 0, 1 }, c.time, 0.52f);
        // kol gercek uzunlugunda uzanir (gerekirse govde o yana kayar); raket cizilen ele bagli
        body = reachArm(body, hand_ == 1, 0.2f);
        Grip grip = handGrip(body, c.avatar, nullptr, hand_ == 1, { 0, 0, 1 }, racketTilt_);
        Vector3 racket = grip.center;
        trackRacket(c.time, racket);

        // 2. oyuncu (iki kisilik): masanin karsi ucunda, bize bakar; kendi sagina adim = dunyada +x
        Body3 body2{};
        Grip grip2{};
        if (two) {
            if (c.body2->valid) {
                float t2 = std::clamp((((*c.body2)[HipCenter].x) - 0.67f) * 2.6f, -1.1f, 1.1f);
                oppX_ += (t2 - oppX_) * (std::min)(1.f, dt * 8.f);
            }
            Vector3 r2 = { oppX_, 0, -PLAYER_Z };
            body2 = c.body2->valid ? toWorld(*c.body2, r2, { 1, 0, 0 }, { 0, 0, -1 }, 0.52f) : idleBody3(r2, { 1, 0, 0 }, { 0, 0, -1 }, c.time, 0.52f);
            body2 = reachArm(body2, true, -0.2f);
            const CharLook l2 = oppLook();
            grip2 = handGrip(body2, AVATAR_HUMAN, &l2, true, { 0, 0, -1 }, 0.f);
            hist2_.push_back({ c.time, grip2.center });
            while (hist2_.size() > 2 && c.time - hist2_.front().t > 0.12f) hist2_.pop_front();
        }

        if (!over_ && (present || state_ != State::Serve)) update(c, dt, body, racket, two ? &grip2.center : nullptr);
        if (!two) moveOpponent(dt);

        // Kamera: oyuncunun hemen arkasinda, basinin ustunde (Kinect Sports gibi).
        // Iki kisilik: ekran ikiye bolunur, her oyuncu kendi arkasindan bakar (1. sol, 2. sag)
        auto follow = [&](Vector3& cp, Vector3& ct, Vector3 p, Vector3 t) {
            cp = Vector3Lerp(cp, p, (std::min)(1.f, dt * 4.f));
            ct = Vector3Lerp(ct, t, (std::min)(1.f, dt * 4.f));
        };
        if (two) {
            follow(camPos_, camTarget_, { playerX_ * 0.85f, 2.35f, -3.95f }, { playerX_ * 0.3f, 0.7f, 1.3f });
            follow(cam2Pos_, cam2Target_, { oppX_ * 0.85f, 2.35f, 3.95f }, { oppX_ * 0.3f, 0.7f, -1.3f });
        } else {
            follow(camPos_, camTarget_, { playerX_ * 0.85f, 2.2f, -3.45f }, { playerX_ * 0.3f, 0.7f, 1.6f });
        }

        // ---------------- cizim ----------------
        Body3 ob = two ? body2 : opponentBody(c.time);
        const CharLook ol = oppLook();
        Grip og = two ? grip2 : handGrip(ob, AVATAR_HUMAN, &ol, true, { 0, 0, -1 }, 0.f);
        if (two) {
            const float hw = VW / 2.f;
            drawView(c, { camPos_, camTarget_, { 0, 1, 0 }, 66.f, CAMERA_PERSPECTIVE }, { 0, 0, hw, (float)VH }, 0, body, grip, ob, og, true);
            drawView(c, { cam2Pos_, cam2Target_, { 0, 1, 0 }, 66.f, CAMERA_PERSPECTIVE }, { hw, 0, hw, (float)VH }, 1, body, grip, ob, og, true);
            DrawRectangle(VW / 2 - 3, 0, 6, VH, { 235, 245, 255, 230 });
            DrawRectangle(VW / 2 - 1, 0, 2, VH, { 40, 120, 210, 255 });
            for (int k = 0; k < 2; ++k) {
                Rectangle tag = { k == 0 ? 14.f : hw + 14.f, VH - 62.f, 70, 48 };
                DrawRectangleRounded(tag, 0.4f, 8, k == 0 ? Color{ 230, 170, 30, 230 } : Color{ 40, 140, 230, 230 });
                textCenter(c.fonts.bold, k == 0 ? "P1" : "P2", tag.x + tag.width / 2, tag.y + 6, 34, WHITE);
            }
        } else {
            drawView(c, { camPos_, camTarget_, { 0, 1, 0 }, 62.f, CAMERA_PERSPECTIVE }, { 0, 0, (float)VW, (float)VH }, 0, body, grip, ob, og, false);
        }

        // ---------------- arayuz ----------------
        drawScore(c);
        std::string hint;
        if (two && !over_ && (!c.body.valid || !c.body2->valid)) {
            std::string w = !c.body.valid && !c.body2->valid ? T("İki oyuncu da kameranın önüne geçsin", "Both players: step in front of the camera")
                          : !c.body.valid ? T("1. oyuncuyu (solda) göremiyorum", "I can't see player 1 (left)") : T("2. oyuncuyu (sağda) göremiyorum", "I can't see player 2 (right)");
            DrawRectangle(0, VH / 2 - 50, VW, 100, { 0, 0, 0, 140 });
            textCenter(c.fonts.light, w, VW / 2.f, VH / 2.f - 24, 44, WHITE);
        }
        else if (!present && !over_) waitingForPlayer(c);
        else if (two && !over_ && state_ == State::Serve && stateTime_ > 0.6f)
            hint = T("Servis sende: raketi topa vur!", "Your serve: hit the ball!");
        else if (!over_ && state_ == State::Serve && server_ == 0 && stateTime_ > 0.6f)
            hint = tossed_ ? T("Şimdi vur!", "Now hit it!") : T("Servis sende: topu boş elinle havaya at, sonra vur!", "Your serve: toss the ball with your free hand, then hit it!");
        else if (!over_ && me_ + opp_ == 0 && state_ == State::Rally && toPlayer_)
            hint = T("Raketi topun önüne getir, savur!", "Put your paddle in front of the ball and swing!");
        if (!hint.empty()) {
            const float cx = two ? (server_ == 0 ? VW * 0.25f : VW * 0.75f) : VW / 2.f, fs = two ? 24.f : 30.f;
            float w = (std::min)(textWidth(c.fonts.regular, hint, fs) + 50, two ? VW / 2.f - 20 : (float)VW);
            DrawRectangleRounded({ cx - w / 2, VH - 92.f, w, 56 }, 0.5f, 12, { 0, 0, 0, 150 });
            textCenter(c.fonts.regular, hint, cx, VH - 78.f, fs, WHITE);
        }
        if (msgTime_ > 0) {
            float a = (std::min)(1.f, msgTime_ * 3.f), pop = 1.f + (std::max)(0.f, msgTime_ - 1.0f) * 1.5f;
            textCenterShadow(c.fonts.bold, msg_, VW / 2.f, VH * 0.3f, 96 * pop, ColorAlpha(msgColor_, a));
        }
        if (over_ && players_ == 2)
            return resultScreen(c, (won_ ? T("1. Oyuncu kazandı!  ", "Player 1 wins!  ") : T("2. Oyuncu kazandı!  ", "Player 2 wins!  ")) + std::to_string(me_) + " - " + std::to_string(opp_),
                                (std::max)(me_, opp_), best_ ? *best_ : me_);
        if (over_) return resultScreen(c, won_ ? T("Kazandın!", "You won!") : T("Kaybettin", "You lost"), me_, best_ ? *best_ : me_);
        return GameAction::None;
    }

    // test ve klavye: oyuncu vurusu
    void forceHit(float speed, float side) { if (state_ == State::Rally && toPlayer_) playerShot(ball_, { side, 0, speed }, false); }

private:
    enum class State { Serve, Rally, Point };
    static constexpr float TABLE_SY = 0.83f;                 // modeli gercek masa yuksekligine indirir
    static constexpr float TOP = 0.913f * TABLE_SY;          // masa yuzeyi (~0.76 m)
    static constexpr float NET_H = 0.148f * TABLE_SY;        // file yuksekligi
    static constexpr float HALF_L = 1.37f, HALF_W = 0.95f;   // masa yari boyu / yari eni
    static constexpr float BALL_R = 0.02f, G = 5.2f;   // hafif agir cekim: top takip edilebilsin
    static constexpr float PLAYER_Z = -2.05f, OPP_Z = 2.0f;
    static constexpr int WIN = 7;

    struct Sample { float t; Vector3 p; };

    void setState(State s) { state_ = s; stateTime_ = 0; }
    void say(const std::string& m, Color col, float t = 1.3f) { msg_ = m; msgColor_ = col; msgTime_ = t; }

    // --- kurallar ---
    void newPoint() {
        setState(State::Serve);
        rally_ = 0; toPlayer_ = false; bounced_ = 0; hitThisWay_ = false;
        ball_ = server_ == 0 ? Vector3{ playerX_ + (hand_ ? -0.35f : 0.35f), 1.1f, PLAYER_Z + 0.45f } : Vector3{ oppX_, 1.1f, OPP_Z - 0.3f };
        hist2_.clear();
        vel_ = {};
        tossed_ = false;
    }
    void pointTo(int who, const std::string& why) {
        if (state_ == State::Point) return;
        (who == 0 ? me_ : opp_)++;
        if (players_ == 2) { cheer_ = 2.5f; say(why, who == 0 ? Color{ 255, 215, 80, 255 } : Color{ 120, 200, 255, 255 }); }
        else if (who == 0) { cheer_ = 2.5f; say(why.empty() ? T("SAYI!", "POINT!") : why, { 110, 235, 140, 255 }); }
        else say(why.empty() ? T("Rakibin sayısı", "Opponent scores") : why, { 255, 110, 110, 255 }, 1.1f);
        if (--servesLeft_ <= 0) { server_ ^= 1; servesLeft_ = 2; }
        if ((me_ >= WIN || opp_ >= WIN) && std::abs(me_ - opp_) >= 2) {
            over_ = true; won_ = me_ > opp_;
            if (won_) cheer_ = 4.f;
            if (best_ && me_ > *best_) *best_ = me_;
        }
        setState(State::Point);
    }

    void update(GameContext& c, float dt, const Body3& body, Vector3 racket, const Vector3* racket2) {
        switch (state_) {
        case State::Serve:
            if (server_ == 0) {
                // gercek servis: top bos elde durur, eli yukari kaldirinca havaya atilir, sonra raketle vurulur
                const Joint fj = hand_ == 1 ? HandLeft : HandRight;    // raketi tutmayan el (varsayilan: sol)
                Vector3 hp = body.valid ? body[fj] : Vector3{ playerX_ + (hand_ ? 0.3f : -0.3f), 1.0f, PLAYER_Z + 0.35f };
                float handVy = dt > 0 ? (hp.y - lastFreeY_) / dt : 0.f;
                lastFreeY_ = hp.y;
                if (!tossed_) {
                    ball_ = Vector3Add(hp, { 0, 0.07f, 0.04f });              // avucun ustunde
                    if (stateTime_ > 0.6f && (handVy > 1.1f || IsKeyPressed(KEY_SPACE))) {
                        tossed_ = true;
                        vel_ = { 0, std::clamp(handVy * 1.15f, 2.4f, 3.6f), 0.15f };
                        if (IsKeyPressed(KEY_SPACE)) vel_.y = 3.0f;
                    }
                } else {
                    vel_.y -= G * dt;
                    ball_ = Vector3Add(ball_, Vector3Scale(vel_, dt));
                    Vector3 v = racketVel();
                    bool contact = Vector3Distance(racket, ball_) < 0.42f && Vector3Length(v) > 0.6f;
                    if (contact || (IsKeyPressed(KEY_SPACE) && vel_.y < 1.5f)) playerShot(ball_, v, true);
                    else if (vel_.y < 0 && ball_.y < hp.y - 0.2f) { tossed_ = false; say(T("Tekrar at!", "Toss again!"), WHITE, 0.9f); }   // vurulamadi: top ele geri doner (ceza yok)
                }
            } else if (racket2) {   // 2. oyuncunun servisi: top onunde asili
                ball_ = { oppX_ + 0.38f, 1.05f + 0.06f * std::sin(stateTime_ * 5.f), -PLAYER_Z - 0.5f };
                Vector3 v = vel2();
                bool contact = Vector3Distance(*racket2, ball_) < 0.4f && Vector3Length(v) > 0.6f;
                if (stateTime_ > 0.6f && (contact || IsKeyPressed(KEY_ENTER))) shotBy(1, ball_, v, true);
            } else {
                ball_ = { oppX_ + 0.1f, 1.0f + std::fabs(std::sin(stateTime_ * 4.f)) * 0.25f, OPP_Z - 0.25f };
                if (stateTime_ > 1.3f) opponentShot(true);
            }
            break;
        case State::Rally:
            stepBall(dt);
            if (toPlayer_) {
                // oyuncunun vurusu: top raketin hizasina gelince yakinsa doner
                if (!hitThisWay_ && ball_.z < racket.z + 0.3f && ball_.z > racket.z - 0.45f) {
                    Vector3 d = Vector3Subtract(ball_, racket);
                    d.z *= 0.4f;
                    if (Vector3Length(d) < 0.42f || IsKeyDown(KEY_SPACE)) playerShot(ball_, racketVel(), false);
                }
                if (state_ == State::Rally && (ball_.z < PLAYER_Z - 1.2f || ball_.y < BALL_R + 0.01f))
                    pointTo(1, racket2 ? T("2. Oyuncunun sayısı!", "Point to Player 2!") : bounced_ == 0 ? T("DIŞARI!", "OUT!") : T("KAÇTI!", "MISSED!"));
            } else if (racket2) {   // top 2. oyuncuya gidiyor
                if (!hitThisWay_ && ball_.z > racket2->z - 0.3f && ball_.z < racket2->z + 0.45f) {
                    Vector3 d = Vector3Subtract(ball_, *racket2);
                    d.z *= 0.4f;
                    if (Vector3Length(d) < 0.42f || IsKeyDown(KEY_ENTER)) shotBy(1, ball_, vel2(), false);
                }
                if (state_ == State::Rally && (ball_.z > -PLAYER_Z + 1.2f || ball_.y < BALL_R + 0.01f))
                    pointTo(0, lastSmash_ ? T("SMAÇ!", "SMASH!") : T("1. Oyuncunun sayısı!", "Point to Player 1!"));
            } else if (ball_.z > OPP_Z - 0.2f && !hitThisWay_) {
                hitThisWay_ = true;
                if (oppReaches()) opponentShot(false);
            } else if (ball_.z > OPP_Z + 1.2f || ball_.y < BALL_R + 0.01f) {
                pointTo(0, lastSmash_ ? T("SMAÇ!", "SMASH!") : T("SAYI!", "POINT!"));
            }
            break;
        case State::Point:
            if (state_ == State::Point && ball_.y > BALL_R) stepBall(dt);
            if (stateTime_ > 1.6f && !over_) newPoint();
            break;
        }
        (void)c; (void)body;
    }

    // Top fizigi: yercekimi, masaya ve yere sekme
    void stepBall(float dt) {
        int steps = 4;
        float h = dt / steps;
        for (int i = 0; i < steps; ++i) {
            vel_.y -= G * h;
            Vector3 p = Vector3Add(ball_, Vector3Scale(vel_, h));
            bool overTable = std::fabs(p.x) <= HALF_W && std::fabs(p.z) <= HALF_L;
            if (overTable && p.y - BALL_R <= TOP && ball_.y - BALL_R >= TOP - 0.01f && vel_.y < 0) {
                p.y = TOP + BALL_R; vel_.y = -vel_.y * 0.86f;
                ++bounced_;
            }
            // file: masanin ortasinda alcaktan gecen top dusurulur
            if ((ball_.z < 0) != (p.z < 0) && std::fabs(p.x) <= HALF_W + 0.1f && p.y - BALL_R < TOP + NET_H && p.y > TOP - 0.05f) {
                vel_.z *= -0.25f; vel_.x *= 0.5f; p.z = ball_.z;
            }
            if (p.y < BALL_R) { p.y = BALL_R; vel_.y = std::fabs(vel_.y) * 0.5f; vel_.x *= 0.7f; vel_.z *= 0.7f; }
            ball_ = p;
        }
        trail_.push_front(ball_);
        if (trail_.size() > 6) trail_.pop_back();
    }

    // from noktasindan, karsi yarida (tx,tz) noktasina T saniyede duser; fileyi asacak kadar yukselir
    void launch(Vector3 from, float tx, float tz, float T) {
        for (int k = 0; k < 12; ++k, T += 0.06f) {
            float vy = (TOP + BALL_R - from.y + 0.5f * G * T * T) / T, vz = (tz - from.z) / T;
            float tn = (0 - from.z) / vz;
            float yn = from.y + vy * tn - 0.5f * G * tn * tn;
            vel_ = { (tx - from.x) / T, vy, vz };
            if (tn < 0 || tn > T || yn > TOP + NET_H + BALL_R + 0.04f) break;
        }
        ball_ = from; bounced_ = 0; hitThisWay_ = false;
        trail_.clear();
        setState(State::Rally);
    }

    void playerShot(Vector3 from, Vector3 v, bool serve) { shotBy(0, from, v, serve); }
    // who 0: masanin -z ucundan +z'ye; who 1 (2. oyuncu): +z ucundan -z'ye
    void shotBy(int who, Vector3 from, Vector3 v, bool serve) {
        const float dirZ = who == 0 ? 1.f : -1.f;
        float speed = Vector3Length(v);
        // ekranda saga savurma dunyada -x: top o yone gider
        float tx = std::clamp(from.x * 0.35f + v.x * 0.16f, -HALF_W + 0.12f, HALF_W - 0.12f);
        float tz = dirZ * std::clamp(0.65f + speed * 0.07f, 0.45f, HALF_L - 0.12f);
        float T = std::clamp(1.05f - speed * 0.11f, 0.42f, 1.05f);
        lastSmash_ = !serve && from.y > TOP + 0.35f && v.y < -1.2f && speed > 3.2f;
        if (lastSmash_) { T = 0.36f; say(T_("SMAÇ!", "SMASH!"), { 255, 220, 80, 255 }, 0.8f); }
        if (serve) T = (std::max)(T, 0.8f);
        float fz = who == 0 ? (std::max)(from.z, -HALF_L - 0.5f) : (std::min)(from.z, HALF_L + 0.5f);
        launch({ from.x, (std::max)(from.y, TOP + 0.12f), fz }, tx, tz, T);
        toPlayer_ = who == 1; ++rally_;
        if (who == 1) oppSwing_ = 1.f;
        shotPower_ = std::clamp((speed - 1.f) / 4.f, 0.f, 1.f) + (lastSmash_ ? 0.6f : 0.f) + std::fabs(tx) * 0.25f;
    }

    // ---------------- zorluk ----------------
    // Bot rakibin zorlugu: ne kadar kacirdigi, ne kadar uzaga yetistigi, ne kadar hizli kostugu,
    // toplari ne kadar acili ve hizli gonderdigi
    struct Level { float missBase, missPower, missRally, reach, speed, spread, spreadGrow, flight; };
    static const Level& levelDef(int l) {
        static const Level defs[3] = {
            { 0.16f, 0.45f, 0.030f, 0.40f, 1.9f, 0.15f, 0.25f, 1.18f },   // kolay: yavas, ortaya, sik kacirir
            { 0.05f, 0.35f, 0.018f, 0.50f, 2.6f, 0.25f, 0.45f, 1.00f },   // orta (eski ayar)
            { 0.02f, 0.20f, 0.008f, 0.62f, 3.4f, 0.38f, 0.55f, 0.86f },   // zor: hizli, kose toplari, nadiren kacirir
        };
        return defs[std::clamp(l, 0, 2)];
    }
    const Level& lv() const { return levelDef(level_); }
    static std::string levelName(int l) {
        return l == 0 ? T("Kolay", "Easy") : l == 1 ? T("Orta", "Normal") : T("Zor", "Hard");
    }
    // rakip topa yetisir mi? hizli, kosede ve sert toplarda kacirma ihtimali artar
    bool oppReaches() {
        // uzun rallilerde rakip yorulur; sert ve acili vuruslar daha cok kacirtir
        const Level& L = lv();
        float miss = L.missBase + shotPower_ * L.missPower + rally_ * L.missRally;
        if (std::fabs(oppHandX() - ball_.x) > L.reach) miss += 0.5f;
        return std::uniform_real_distribution<float>(0, 1)(rng_) > miss;
    }

    void opponentShot(bool serve) {
        oppSwing_ = 1.f;
        float diff = std::clamp((me_ + opp_) / 12.f + rally_ / 10.f, 0.f, 1.f);
        std::uniform_real_distribution<float> U(-1.f, 1.f);
        const Level& L = lv();
        float tx = U(rng_) * (L.spread + L.spreadGrow * diff);
        float tz = -std::clamp(0.7f + 0.4f * std::fabs(U(rng_)), 0.5f, HALF_L - 0.15f);
        float T = serve ? 1.05f : (1.0f - 0.3f * diff + 0.1f * U(rng_)) * L.flight;
        Vector3 from = { ball_.x, (std::max)(ball_.y, TOP + 0.15f), (std::min)(ball_.z, OPP_Z - 0.2f) };
        launch(from, tx, tz, T);
        toPlayer_ = true;
        ++rally_;
    }

    // --- rakip ---
    float oppHandX() const { return oppX_ + oppHandOff_; }
    void moveOpponent(float dt) {
        float want = 0.f;
        if (state_ == State::Rally && !toPlayer_ && vel_.z > 0.01f) {
            float t = (OPP_Z - 0.2f - ball_.z) / vel_.z;
            want = ball_.x + vel_.x * (std::max)(0.f, t);
        } else if (state_ == State::Serve && server_ == 1) want = 0.1f;
        float target = std::clamp(want - oppHandOff_, -1.4f, 1.4f);
        float maxV = lv().speed * dt;
        oppX_ += std::clamp(target - oppX_, -maxV, maxV);
    }
    Body3 opponentBody(float time) {
        Skeleton n = idleBody(0.5f * VW, 0.55f * VH, 100.f, time);
        float sw = oppSwing_;
        auto put = [&](Joint j, float x, float y) { n.joints[j] = { 0.5f * VW + x * 100.f, 0.55f * VH + y * 100.f, TrackState::Tracked }; };
        // raket kolu (sag) one ve yana uzanir, vururken savrulur; dizler hafif bukuk (hazir durus)
        put(ElbowRight, 0.55f, -0.72f); put(WristRight, 0.78f - sw * 0.5f, -0.62f - sw * 0.25f); put(HandRight, 0.86f - sw * 0.55f, -0.62f - sw * 0.3f);
        put(ElbowLeft, -0.5f, -0.6f); put(WristLeft, -0.55f, -0.35f); put(HandLeft, -0.55f, -0.27f);
        for (auto& j : n.joints) { j.x /= VW; j.y /= VH; }
        Body3 b = toWorld(n, { oppX_, 0, OPP_Z + 0.5f }, { 1, 0, 0 }, { 0, 0, -1 }, 0.5f);
        b.j[HandRight] = Vector3Add(b.j[HandRight], { 0, 0, -0.3f - sw * 0.2f });
        b.j[WristRight] = Vector3Add(b.j[WristRight], { 0, 0, -0.25f - sw * 0.15f });
        oppHandOff_ = b.j[HandRight].x - oppX_;
        return b;
    }
    CharLook oppLook() const {
        CharLook l = playerCharLook();
        l.character = (l.character + 2) % static_cast<int>(CharacterModels::list().size());
        l.height = 1;
        return l;
    }

    // --- raket tutusu ---
    // Sap elde, ayna on kolun devaminda ve biraz yukari kalkik (raket dik tutulur), yuzu fileye bakar.
    // Vurus noktasi aynanin ortasidir.
    struct Grip { Vector3 hand, dir, face, center; };
    static constexpr float RACKET_S = 1.35f;
    static Grip gripOf(const Body3& b, Joint handJ, Joint elbowJ, Vector3 toNet, float tilt) {
        Vector3 fore = Vector3Subtract(b[handJ], b[elbowJ]);
        fore = Vector3Length(fore) < 1e-3f ? Vector3{ 0, 1, 0 } : Vector3Normalize(fore);
        return gripAt(b[handJ], fore, toNet, tilt);
    }
    // Cizilen elin icinde: insan avatarinda karakter modelinin eli, digerlerinde iskeletin eli
    static Grip handGrip(const Body3& b, int avatar, const CharLook* look, bool right, Vector3 toNet, float tilt) {
        Vector3 hand, fore;
        avatarHand(b, avatar, right ? HandRight : HandLeft, hand, fore, look);
        return gripAt(hand, fore, toNet, tilt);
    }
    static Grip gripAt(Vector3 hand, Vector3 fore, Vector3 toNet, float tilt) {
        Grip g;
        g.hand = hand;
        Vector3 dir = Vector3Normalize(Vector3Add(fore, { 0, 0.9f, 0 }));
        dir = Vector3RotateByAxisAngle(dir, toNet, tilt);
        Vector3 face = Vector3Subtract(toNet, Vector3Scale(dir, Vector3DotProduct(toNet, dir)));
        g.dir = dir;
        g.face = Vector3Length(face) < 1e-3f ? Vector3{ 0, 1, 0 } : Vector3Normalize(face);
        g.center = Vector3Add(g.hand, Vector3Scale(dir, 0.17f * RACKET_S));
        return g;
    }
    // Kamerada el kucuk bir alanda gezer: hedef, omuza gore buyutulmus el konumudur (masanin tamamina
    // yetisirsin). Kol yine de gercek uzunlugunda kalir: hedef kolun yetisemeyecegi kadar uzaksa govde o
    // yana kayar (adim atar gibi), el hedefe ulasir. Boylece raket her zaman cizilen elin icindedir.
    static Body3 reachArm(const Body3& b, bool right, float dz) {
        const Joint sj = right ? ShoulderRight : ShoulderLeft, ej = right ? ElbowRight : ElbowLeft,
                    wj = right ? WristRight : WristLeft, hj = right ? HandRight : HandLeft;
        Body3 a = b;
        Vector3 sh = b[sj], d = Vector3Subtract(b[hj], sh);
        Vector3 target = { sh.x + d.x * 1.45f, sh.y + d.y * 1.3f, b[hj].z + dz };
        const float l1 = Vector3Distance(b[sj], b[ej]), lw = Vector3Distance(b[ej], b[wj]), lh = Vector3Distance(b[wj], b[hj]);
        const float l2 = lw + lh, reach = (l1 + l2) * 0.97f;
        if (l1 < 1e-3f || l2 < 1e-3f) return a;
        // yetisilemeyen kisim: yatayda govdeyi kaydir
        Vector3 to = Vector3Subtract(target, sh);
        float D = Vector3Length(to);
        if (D > reach) {
            Vector3 reachable = Vector3Add(sh, Vector3Scale(to, reach / D));
            Vector3 shift = { target.x - reachable.x, 0, 0 };
            for (auto& p : a.j) p = Vector3Add(p, shift);
            sh = a[sj];
            to = Vector3Subtract(target, sh);
            D = Vector3Length(to);
            if (D > reach) { to = Vector3Scale(to, reach / D); D = reach; }
        }
        if (D < 1e-3f) return a;
        // iki kemikli IK: dirsek, kolun mevcut bukulme yonunde kalir
        Vector3 n = Vector3Scale(to, 1.f / D);
        Vector3 bend = Vector3Subtract(a[ej], sh);
        bend = Vector3Subtract(bend, Vector3Scale(n, Vector3DotProduct(bend, n)));
        if (Vector3Length(bend) < 1e-3f) bend = Vector3Subtract({ 0, -1, 0 }, Vector3Scale(n, -n.y));
        if (Vector3Length(bend) < 1e-3f) bend = { 0, 0, -1 };
        bend = Vector3Normalize(bend);
        float along = (l1 * l1 - l2 * l2 + D * D) / (2 * D);
        float h = std::sqrt((std::max)(0.f, l1 * l1 - along * along));
        Vector3 elbow = Vector3Add(Vector3Add(sh, Vector3Scale(n, along)), Vector3Scale(bend, h));
        Vector3 hand = Vector3Add(sh, to);
        a.j[ej] = elbow;
        a.j[wj] = Vector3Lerp(elbow, hand, lw / l2);
        a.j[hj] = hand;
        return a;
    }

    // Bir bakis acisindan tum sahne. own: bu ekranin oyuncusu (0 ya da 1); kendisi yari saydam cizilir
    void drawView(GameContext& c, Camera3D cam, Rectangle vp, int own, const Body3& body, const Grip& grip,
                  const Body3& ob, const Grip& og, bool split) {
        DrawRectangleGradientV((int)vp.x, (int)vp.y, (int)vp.width, (int)vp.height, { 70, 150, 230, 255 }, { 190, 230, 255, 255 });   // Frutiger gokyuzu
        auto& L = r3d::light();
        L.eye = cam.position; L.sun = Vector3Normalize({ -0.3f, 1.f, -0.4f }); L.fill = Vector3Normalize({ 0.6f, 0.5f, 0.6f });
        L.ambient = 0.62f; L.sunK = 0.55f; L.fillK = 0.22f; L.specK = 0.5f; L.shininess = 28.f;
        L.fogColor = { 190, 225, 250, 255 }; L.fogStart = 16.f; L.fogEnd = 45.f;
        if (split) r3d::beginSceneViewport(cam, vp.x, vp.y, vp.width, vp.height);
        else r3d::beginScene(cam);
        drawArena(c.accent);
        drawCrowd();
        r3d::drawStatic(r3d::model("tt_table_tennis"), MatrixScale(1.f, TABLE_SY, 1.f), WHITE, 0.5f, tableCache_[own]);
        drawBall();
        // once karsidaki oyuncu (opak), en son bu ekranin oyuncusu yari saydam: top ve rakip arkasinda gorunsun
        auto drawP1 = [&](float alpha) {
            r3d::light().alpha = alpha;
            if (c.avatar == AVATAR_HUMAN) {   // sapka/kask masayi kapatmasin
                CharLook me = playerCharLook(); me.headgear = false;
                if (!drawCharacter3D(body, me, c.time)) drawAvatar3D(body, c.avatar, c.accent, cam.position);
            } else drawAvatar3D(body, c.avatar, c.accent, cam.position);
            r3d::light().alpha = 1.f;
            drawRacket(grip);
        };
        auto drawP2 = [&](float alpha) {
            r3d::light().alpha = alpha;
            if (!drawCharacter3D(ob, oppLook(), c.time)) drawAvatar3D(ob, 1, { 220, 60, 60, 255 }, cam.position);
            r3d::light().alpha = 1.f;
            drawRacket(og);
        };
        if (own == 0) { drawP2(1.f); drawAvatarShadow(ob); drawAvatarShadow(body); drawP1(0.35f); }
        else { drawP1(1.f); drawAvatarShadow(body); drawAvatarShadow(ob); drawP2(0.35f); }
        if (split) r3d::endSceneViewport();
        else r3d::endScene();
    }
    Vector3 vel2() const {
        if (hist2_.size() < 2) return {};
        float dt = hist2_.back().t - hist2_.front().t;
        if (dt < 0.02f) return {};
        return Vector3Scale(Vector3Subtract(hist2_.back().p, hist2_.front().p), 1.f / dt);
    }
    void trackRacket(float t, Vector3 p) {
        hist_.push_back({ t, p });
        while (hist_.size() > 2 && t - hist_.front().t > 0.12f) hist_.pop_front();
        Vector3 v = racketVel();
        racketTilt_ += (std::clamp(v.x * 0.12f, -0.7f, 0.7f) - racketTilt_) * 0.3f;   // savururken raket yatar
    }
    Vector3 racketVel() const {
        if (hist_.size() < 2) return {};
        float dt = hist_.back().t - hist_.front().t;
        if (dt < 0.02f) return {};
        return Vector3Scale(Vector3Subtract(hist_.back().p, hist_.front().p), 1.f / dt);
    }
    // model: sap orijinde, ayna -z yonunde, yuzu +y. Sutunlar: X = Y x Z, Y = yuz, Z = -ayna yonu
    static void drawRacket(const Grip& g) {
        Vector3 Z = Vector3Negate(g.dir), Y = g.face, X = Vector3CrossProduct(Y, Z);
        Vector3 o = Vector3Subtract(g.hand, Vector3Scale(g.dir, 0.03f));   // sap avucun icinde
        const float k = RACKET_S;
        Matrix m = { X.x * k, Y.x * k, Z.x * k, o.x,
                     X.y * k, Y.y * k, Z.y * k, o.y,
                     X.z * k, Y.z * k, Z.z * k, o.z,
                     0, 0, 0, 1 };
        r3d::draw(r3d::model("tt_racket"), m, WHITE, 0.6f);
    }

    void drawBall() {
        const float s = 2.4f;   // ekranda gorunsun diye biraz buyuk
        for (size_t i = 1; i < trail_.size() && state_ == State::Rally; ++i)
            r3d::ballLo(trail_[i], BALL_R * s * (1.f - i * 0.12f), ColorAlpha({ 255, 250, 220, 255 }, 0.35f - i * 0.05f));
        r3d::draw(r3d::model("tt_ball"), r3d::trs(ball_, { s, s, s }), { 255, 245, 225, 255 }, 0.9f);
        bool overTable = std::fabs(ball_.x) <= HALF_W && std::fabs(ball_.z) <= HALF_L;
        float gy = overTable ? TOP + 0.002f : 0.f;
        r3d::shadow({ ball_.x, gy, ball_.z }, 0.03f, std::clamp(0.45f - (ball_.y - gy) * 0.3f, 0.08f, 0.45f));
    }

    // --- sahne ---
    void drawArena(Color accent) {
        r3d::ground(-14.f, -10.f, 14.f, 16.f, -0.01f, { 120, 200, 235, 255 }, 0.3f);           // salon zemini
        r3d::ground(-4.5f, -4.f, 4.5f, 5.5f, 0.f, { 40, 120, 210, 255 }, 0.7f);                  // oyun alani (parlak mavi)
        auto line = [&](float x0, float z0, float x1, float z1) { r3d::ground(x0, z0, x1, z1, 0.003f, { 235, 245, 255, 255 }, 0.4f); };
        line(-4.5f, -4.f, 4.5f, -3.94f); line(-4.5f, 5.44f, 4.5f, 5.5f); line(-4.5f, -4.f, -4.44f, 5.5f); line(4.44f, -4.f, 4.5f, 5.5f);
        // oyun alanini cevreleyen alcak panolar
        for (int i = -4; i < 4; ++i) {
            Color col = i % 2 ? accent : Color{ 235, 245, 255, 255 };
            r3d::cube({ i * 1.1f + 0.55f, 0.3f, 5.8f }, { 1.05f, 0.6f, 0.08f }, col, 0, 0.8f);
        }
        for (float sx : { -1.f, 1.f })
            for (int i = 0; i < 8; ++i) {
                Color col = i % 2 ? accent : Color{ 235, 245, 255, 255 };
                r3d::cube({ sx * 4.8f, 0.3f, -3.4f + i * 1.15f }, { 0.08f, 0.6f, 1.1f }, col, 0, 0.8f);
            }
        if (players_ == 2) {   // iki kisilik: 2. oyuncu 1. oyuncunun tarafina bakar, orasi da dolu olsun
            for (int i = -4; i < 4; ++i)
                r3d::cube({ i * 1.1f + 0.55f, 0.3f, -4.3f }, { 1.05f, 0.6f, 0.08f }, i % 2 ? accent : Color{ 235, 245, 255, 255 }, 0, 0.8f);
            for (int row = 0; row < 6; ++row)
                r3d::cube({ 0, 0.25f + row * 0.5f, -7.f - row * 1.f }, { 16.f, 0.5f, 1.f }, row % 2 ? Color{ 200, 225, 245, 255 } : Color{ 215, 235, 250, 255 }, 0, 0.4f);
        }
        // tribun basamaklari
        for (int row = 0; row < 6; ++row) {
            Color st = row % 2 ? Color{ 200, 225, 245, 255 } : Color{ 215, 235, 250, 255 };
            r3d::cube({ 0, 0.25f + row * 0.5f, 8.5f + row * 1.f }, { 16.f, 0.5f + row * 0.0f, 1.f }, st, 0, 0.4f);
            for (float sx : { -1.f, 1.f }) r3d::cube({ sx * (6.2f + row * 1.f), 0.25f + row * 0.5f, 2.f }, { 1.f, 0.5f, 12.f }, st, 0, 0.4f);
        }
    }

    void drawCrowd() {
        if (!r3d::hasModel("crowd_body")) return;
        struct Fan { Vector3 p; float yaw, phase, size; Color col; std::vector<Color> cb, cl, cr; bool back = false; };
        static std::vector<Fan> fans;
        if (fans.empty()) {
            static const Color aero[] = { { 40, 200, 240, 255 }, { 120, 220, 70, 255 }, { 90, 160, 255, 255 }, { 225, 240, 252, 255 },
                                          { 20, 190, 175, 255 }, { 150, 140, 255, 255 }, { 170, 235, 255, 255 }, { 60, 230, 160, 255 } };
            std::mt19937 r(11);
            std::uniform_real_distribution<float> U(0.f, 1.f);
            for (int row = 0; row < 6; ++row) {
                float y = 0.5f + row * 0.5f;
                for (int i = 0; i < 16; ++i)   // rakibin arkasi
                    if (U(r) > 0.2f) fans.push_back({ { -7.5f + (i + 0.3f + 0.4f * U(r)) * (15.f / 16.f), y, 8.5f + row * 1.f }, PI / 2, U(r) * 6.28f, 0, aero[r() % 8] });
                for (int i = 0; i < 16; ++i)   // 1. oyuncunun arkasi (sadece iki kisilikte gorunur)
                    if (U(r) > 0.2f) { fans.push_back({ { -7.5f + (i + 0.3f + 0.4f * U(r)) * (15.f / 16.f), y, -7.f - row * 1.f }, -PI / 2, U(r) * 6.28f, 0, aero[r() % 8] }); fans.back().back = true; }
                for (int s = -1; s <= 1; s += 2)
                    for (int i = 0; i < 10; ++i)   // yanlar
                        if (U(r) > 0.25f) fans.push_back({ { s * (6.2f + row * 1.f), y, -3.5f + (i + 0.3f + 0.4f * U(r)) * 1.1f }, s < 0 ? 0.f : PI, U(r) * 6.28f, 0, aero[r() % 8] });
            }
            for (auto& f : fans) f.size = 1.0f + 0.2f * U(r);
        }
        const auto& bodyM = r3d::model("crowd_body");
        const auto& la = r3d::model("crowd_larm");
        const auto& ra = r3d::model("crowd_rarm");
        r3d::outlineSuspended() = true;
        const float t = crowdTime_, ex = std::clamp(cheer_ / 1.5f, 0.f, 1.f);
        // ralli uzadikca seyirci heyecanlanir: bas sallar
        const float tense = std::clamp(rally_ / 8.f, 0.f, 1.f) * (state_ == State::Rally ? 1.f : 0.f);
        for (const auto& f : fans) {
            if (f.back && players_ != 2) continue;
            float ph = t * (ex > 0 ? 9.f : 2.f) + f.phase;
            float hop = ex * std::fabs(std::sin(ph)) * 0.35f + (1 - ex) * 0.02f * std::sin(ph);
            float sway = (1 - ex) * (0.1f + 0.1f * tense) * std::sin(t * (1.3f + tense * 3.f) + f.phase);
            float armUp = ex * (1.9f + 0.5f * std::sin(ph * 1.3f)) + (1 - ex) * 0.15f * (0.5f + 0.5f * std::sin(t * 0.9f + f.phase * 2.f));
            Matrix base = MatrixMultiply(MatrixMultiply(MatrixScale(f.size, f.size, f.size), MatrixRotateX(sway)),
                                         MatrixMultiply(MatrixRotateY(f.yaw), MatrixTranslate(f.p.x, f.p.y + hop, f.p.z)));
            if (f.cb.empty()) {   // isik bir kez, dinlenme durusunda hesaplanir; sonra sadece hareket ettirilir
                Matrix rest = MatrixMultiply(MatrixScale(f.size, f.size, f.size), MatrixMultiply(MatrixRotateY(f.yaw), MatrixTranslate(f.p.x, f.p.y, f.p.z)));
                auto& ff = const_cast<Fan&>(f);
                ff.cb = r3d::bakeColors(bodyM, rest, f.col, 1.f); ff.cl = r3d::bakeColors(la, rest, f.col, 1.f); ff.cr = r3d::bakeColors(ra, rest, f.col, 1.f);
            }
            r3d::drawPrelit(bodyM, base, f.cb);
            for (int k = 0; k < 2; ++k) {   // kollar omuz etrafinda disari/yukari doner
                float sz = k == 0 ? -0.17f : 0.17f, ang = (k == 0 ? 1.f : -1.f) * armUp;
                Matrix arm = MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -0.3f, -sz), MatrixRotateX(ang)), MatrixTranslate(0, 0.3f, sz));
                r3d::drawPrelit(k == 0 ? la : ra, MatrixMultiply(arm, base), k == 0 ? f.cl : f.cr);
            }
        }
        r3d::outlineSuspended() = false;
    }

    void drawScore(GameContext& c) {
        std::string l = players_ == 2 ? T("1. Oyuncu", "Player 1") : T("Sen", "You");
        std::string o = players_ == 2 ? T("2. Oyuncu", "Player 2") : T("Rakip", "Opponent") + std::string(" · ") + levelName(level_);
        // kutu, uzun yazilar (or. "Opponent · Normal") skorun ustune binmesin diye genisler
        const float side = (std::max)(textWidth(c.fonts.regular, l, 30), textWidth(c.fonts.regular, o, 30));
        const float w = (std::max)(520.f, 2 * side + 2 * 24 + 180), x = VW / 2.f - w / 2;
        DrawRectangleRounded({ x, 12, w, 70 }, 0.4f, 10, { 0, 0, 0, 150 });
        text(c.fonts.regular, l, x + 24, 30, 30, WHITE);
        textCenter(c.fonts.bold, std::to_string(me_) + " - " + std::to_string(opp_), VW / 2.f, 18, 48, { 255, 215, 80, 255 });
        text(c.fonts.regular, o, x + w - 24 - textWidth(c.fonts.regular, o, 30), 30, 30, WHITE);
        // servis kimde
        DrawCircleV({ server_ == 0 ? x + 12.f : x + w - 12.f, 47 }, 6, { 120, 230, 255, 255 });
    }
    static const char* T_(const char* tr, const char* en) { return T(tr, en); }

    int* best_ = nullptr;
    int level_ = 1;
    State state_ = State::Serve;
    float stateTime_ = 0, msgTime_ = 0, cheer_ = 0, crowdTime_ = 0;
    int me_ = 0, opp_ = 0, server_ = 0, servesLeft_ = 2, rally_ = 0, bounced_ = 0, hand_ = 1;
    bool over_ = false, won_ = false, toPlayer_ = false, hitThisWay_ = false, lastSmash_ = false;
    float playerX_ = 0, oppX_ = 0, oppHandOff_ = 0.45f, oppSwing_ = 0, racketTilt_ = 0, shotPower_ = 0;
    bool tossed_ = false;
    float lastFreeY_ = 0;
    Vector3 ball_{}, vel_{}, camPos_{}, camTarget_{}, cam2Pos_{}, cam2Target_{};
    std::deque<Sample> hist_, hist2_;
    int players_ = 1;
    r3d::Baked tableCache_[2];   // her bakis acisinin kendi isik onbellegi
    std::deque<Vector3> trail_;
    std::string msg_;
    Color msgColor_ = WHITE;
    std::mt19937 rng_{ std::random_device{}() };
};
