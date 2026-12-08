// Ataby Kinext - ekran efektleri ("juice"): parcaciklar, konfeti, sok dalgasi, ucan puan yazilari, flas
// Hepsi 2D: oyun sahnesinin ustune, arayuzden once ya da sonra cizilir. 3D konumlar GetWorldToScreenEx ile ekrana cevrilir.
#pragma once
#include "ui.hpp"
#include <random>
#include <string>
#include <vector>

namespace fx {

inline const Color PARTY[] = { { 255, 80, 110, 255 }, { 255, 205, 40, 255 }, { 70, 215, 110, 255 },
                               { 60, 170, 255, 255 }, { 190, 100, 255, 255 }, { 255, 140, 40, 255 } };

class Layer {
public:
    // Patlama: bir noktadan her yone sacilan parcaciklar (yercekimiyle duser)
    void burst(Vector2 at, Color c, int n = 18, float speed = 380.f, float size = 7.f) {
        for (int i = 0; i < n; ++i) {
            float a = U(0, 6.2832f), s = speed * U(0.35f, 1.f);
            Color col = i % 4 == 0 ? Color{ 255, 255, 255, 255 } : c;
            parts_.push_back({ at, { std::cos(a) * s, std::sin(a) * s - speed * 0.25f }, 0, U(0.45f, 0.8f), size * U(0.6f, 1.2f),
                               U(0, 6.28f), U(-12, 12), col, i % 3 == 0 ? 1 : 0, 900.f });
        }
    }
    // Konfeti yagmuru: ekranin ustunden dusen renkli kagitlar
    void confetti(int n = 140, const Color* cols = PARTY, int ncol = 6) {
        for (int i = 0; i < n; ++i)
            parts_.push_back({ { U(0, VW), U(-VH * 0.6f, -10) }, { U(-60, 60), U(120, 320) }, 0, U(2.4f, 3.6f), U(7, 13),
                               U(0, 6.28f), U(-8, 8), cols[i % ncol], 2, 160.f });
    }
    // Konfeti patlamasi: bir noktadan yukari fiskiran konfeti (strike, rekor)
    void confettiBurst(Vector2 at, int n = 80) {
        for (int i = 0; i < n; ++i) {
            float a = U(-2.6f, -0.55f), s = U(420, 900);
            parts_.push_back({ at, { std::cos(a) * s, std::sin(a) * s }, 0, U(1.8f, 2.8f), U(7, 12),
                               U(0, 6.28f), U(-10, 10), PARTY[i % 6], 2, 700.f });
        }
    }
    // Sok dalgasi: buyuyerek kaybolan halka
    void ring(Vector2 at, Color c, float radius = 70.f, float dur = 0.35f) { rings_.push_back({ at, c, 0, dur, radius }); }
    // Ucan yazi: puan / combo. Once buyuyerek "pop" yapar, sonra yukari suzulup kaybolur
    void popup(Vector2 at, const std::string& s, Color c, float size = 40.f, float dur = 0.9f) { pops_.push_back({ at, s, c, 0, dur, size }); }
    // Tum ekrani kisa sure renkle kapla
    void flash(Color c, float strength = 0.45f, float dur = 0.25f) { flashC_ = c; flashA_ = strength; flashMax_ = strength; flashDur_ = dur; }

    void clear() { parts_.clear(); rings_.clear(); pops_.clear(); flashA_ = 0; }
    bool busy() const { return !parts_.empty() || !rings_.empty() || !pops_.empty() || flashA_ > 0; }

    void update(float dt) {
        for (auto& p : parts_) {
            p.t += dt;
            p.v.y += p.grav * dt;
            if (p.shape == 2) {   // konfeti: hava direnci + yaprak gibi salinim
                p.v.x *= std::exp(-1.6f * dt);
                if (p.v.y > 260.f) p.v.y = 260.f;
                p.v.x += std::sin(p.t * 5.f + p.rot) * 120.f * dt;
            }
            p.p.x += p.v.x * dt; p.p.y += p.v.y * dt;
            p.rot += p.spin * dt;
        }
        parts_.erase(std::remove_if(parts_.begin(), parts_.end(), [](const P& p) { return p.t >= p.life || p.p.y > VH + 40; }), parts_.end());
        for (auto& r : rings_) r.t += dt;
        rings_.erase(std::remove_if(rings_.begin(), rings_.end(), [](const R& r) { return r.t >= r.dur; }), rings_.end());
        for (auto& q : pops_) q.t += dt;
        pops_.erase(std::remove_if(pops_.begin(), pops_.end(), [](const Pop& q) { return q.t >= q.dur; }), pops_.end());
        if (flashA_ > 0) flashA_ = (std::max)(0.f, flashA_ - flashMax_ / flashDur_ * dt);
    }

    void draw(const Fonts& f) const {
        for (const auto& r : rings_) {
            float k = r.t / r.dur, e = 1.f - (1.f - k) * (1.f - k);
            float rad = r.radius * (0.3f + 0.7f * e), w = 10.f * (1.f - k) + 1.5f;
            DrawRing(r.at, rad - w, rad, 0, 360, 48, ColorAlpha(r.c, 0.85f * (1.f - k)));
        }
        for (const auto& p : parts_) {
            float fade = std::clamp((p.life - p.t) / 0.35f, 0.f, 1.f);
            Color c = ColorAlpha(p.c, fade);
            if (p.shape == 0) DrawCircleV(p.p, p.size * (0.5f + 0.5f * fade), c);
            else if (p.shape == 1) DrawPoly(p.p, 4, p.size * 0.8f, p.rot * 57.3f, c);
            else {   // konfeti: donerken daralip genisleyen dikdortgen (3D'de donuyor gibi)
                float w = p.size * std::fabs(std::cos(p.t * 6.f + p.rot)) + 1.5f;
                DrawRectanglePro({ p.p.x, p.p.y, w, p.size * 0.55f }, { w / 2, p.size * 0.275f }, p.rot * 57.3f, c);
            }
        }
        for (const auto& q : pops_) {
            float k = q.t / q.dur;
            float pop = k < 0.15f ? 0.6f + k / 0.15f * 0.7f : (k < 0.3f ? 1.3f - (k - 0.15f) / 0.15f * 0.3f : 1.f);
            float a = k < 0.6f ? 1.f : 1.f - (k - 0.6f) / 0.4f;
            textCenterShadow(f.bold, q.s, q.at.x, q.at.y - q.size * pop / 2 - k * 70.f, q.size * pop, ColorAlpha(q.c, a));
        }
        if (flashA_ > 0) DrawRectangle(0, 0, VW, VH, ColorAlpha(flashC_, flashA_));
    }

private:
    struct P { Vector2 p, v; float t, life, size, rot, spin; Color c; int shape; float grav; };
    struct R { Vector2 at; Color c; float t, dur, radius; };
    struct Pop { Vector2 at; std::string s; Color c; float t, dur, size; };
    float U(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng_); }

    std::vector<P> parts_;
    std::vector<R> rings_;
    std::vector<Pop> pops_;
    Color flashC_ = WHITE;
    float flashA_ = 0, flashMax_ = 1, flashDur_ = 0.25f;
    std::mt19937 rng_{ std::random_device{}() };
};

// Buyuk kutlama yazisinin arkasinda donen isik huzmeleri (STRIKE!, rekor)
inline void rays(Vector2 c, float time, Color col, float alpha, float radius = 520.f) {
    if (alpha <= 0) return;
    const int n = 14;
    for (int i = 0; i < n; ++i) {
        float a0 = time * 0.6f + i * 6.2832f / n, a1 = a0 + 6.2832f / n * 0.45f;
        DrawTriangle(c, { c.x + std::cos(a1) * radius, c.y + std::sin(a1) * radius }, { c.x + std::cos(a0) * radius, c.y + std::sin(a0) * radius },
                     ColorAlpha(col, alpha * 0.15f));
    }
    for (int i = 6; i >= 1; --i) DrawCircleV(c, radius * 0.45f * i / 6.f, ColorAlpha(col, alpha * 0.07f));   // yumusak parilti (surumden bagimsiz)
}

// 3D noktayi ekran koordinatina cevir (sanal cozunurluk)
inline Vector2 toScreen(Vector3 p, Camera3D cam) { return GetWorldToScreenEx(p, cam, VW, VH); }

}  // namespace fx
