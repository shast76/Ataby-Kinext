// Kinext 1.0 Dashboard - Xbox One (2013-2015) tarzi ana ekran, magaza ve oyunlar
//   El: elini kaldir, imleci bir kutunun ustunde tut (halka dolunca secilir)
//   Fare: tikla    ESC: oyundan cik / ana sayfaya don    F11: tam ekran
#include "../tracker.hpp"
#include "game_balloon.hpp"
#include "game_dodge.hpp"
#include "game_bowling.hpp"
#include "game_tabletennis.hpp"
#include "game_archery.hpp"
#include "game_golf.hpp"
#include "game_aeroroad.hpp"
#include "settings.hpp"
#include "../recorder.hpp"
#include <cstdlib>
#include <cstdio>
#ifdef _WIN32
// windows.h raylib ile cakistigi icin sadece MessageBoxW bildirilir (user32)
extern "C" __declspec(dllimport) int __stdcall MessageBoxW(void* hwnd, const wchar_t* text, const wchar_t* caption, unsigned type);
#endif
#include "../xenia_bridge.hpp"
#include <filesystem>
#include <random>
#ifndef KINEXT_VERSION
#define KINEXT_VERSION "dev"
#endif
#include <map>
#include <memory>

enum class Scene { PickLanguage, PickColor, PickAvatar, Dashboard, Playing, Calibrate, Phone, EditAvatar, PickPlayers };
enum class Tab { Home, Games, Store, Settings };

class App {
public:
    void notify(const std::string& msg) { toast(msg); }
    App(Fonts& f, Settings& s, Tracker& tr, bool trackerOk, Texture2D logo)
        : f_(f), s_(s), tracker_(tr), trackerOk_(trackerOk), logo_(logo) {
        games_["balloon"] = std::make_unique<BalloonGame>(&s_.best["balloon"]);
        games_["dodge"] = std::make_unique<DodgeGame>(&s_.best["dodge"]);
        games_["bowling"] = std::make_unique<BowlingGame>(&s_.best["bowling"]);
        games_["tabletennis"] = std::make_unique<TableTennisGame>(&s_.best["tabletennis"]);
        games_["archery"] = std::make_unique<ArcheryGame>(&s_.best["archery"]);
        games_["aeroroad"] = std::make_unique<AeroRoadGame>(&s_.best["aeroroad"]);   // golfun yerine (golf kodu arsivde)
        cameraNames_ = tracker_.cameraNames();
        setLang(s_.lang);
        CharacterLibrary::get().refresh();
        resolveAvatar();
        if (!s_.look.empty()) avatarcfg::player().load(s_.look);
        else avatarcfg::player().randomize(static_cast<unsigned>(std::time(nullptr)));
        scene_ = s_.setupDone ? Scene::Dashboard : Scene::PickLanguage;
    }

    bool quit = false;
    XeniaBridge xenia_;

    void frame(float dt) {
        time_ += dt;
        setLang(s_.lang);
        TrackerState ts = tracker_.state();
        body_ = ts.skeleton;
        body2_ = Skeleton{};
        playerCount_ = ts.playerCount;
        if (multiOn_ && ts.multiplayer) { body_ = ts.players[0]; body2_ = ts.players[1]; }
        // ust vucut modu ya da kamera bacaklari gormuyorsa: bacaklar govdeden tahmin edilir
        if (body_.valid && (s_.upperOnly || !legsVisible(body_))) lockLegs(body_);
        if (body2_.valid && (s_.upperOnly || !legsVisible(body2_))) lockLegs(body2_);
        xenia_.send(body_);   // Xenia'daki Kinect oyunlari icin (Kinext yamasi ile)
        fps_ = ts.fps;
        camIndex_ = ts.camIndex;
        backend_ = ts.backend;
        phoneActive_ = ts.phone;
        phoneApp_ = ts.phoneApp;
        phoneUrlNow_ = ts.phoneUrl;
        phoneError_ = ts.phoneError;
        phoneConnecting_ = ts.phoneConnecting;
        accent_ = ACCENTS[std::clamp(s_.accent, 0, ACCENT_COUNT - 1)].color;

        escHandled_ = confirmReset_ && backPressed();
        ui_.setHandMode(s_.hand);
        // Kalibrasyon sirasinda eski olcum kullanilmasin (yanlis olcum imleci kilitleyebilir)
        Ui::Calibration cal;
        if (s_.calValid && !(scene_ == Scene::Calibrate && calStep_ < 3))
            cal = { true, s_.calSide, { s_.calTLx, s_.calTLy }, { s_.calBRx, s_.calBRy } };
        ui_.setCalibration(cal);
        updateCharacters(dt);
        ui_.begin(dt, body_);
        switch (scene_) {
        case Scene::PickLanguage: pickLanguage(); break;
        case Scene::PickColor:  pickColor(); break;
        case Scene::PickAvatar: pickAvatar(); break;
        case Scene::Dashboard:  dashboard(); break;
        case Scene::Playing:    playing(dt); break;
        case Scene::Calibrate:  calibrate(dt); break;
        case Scene::Phone:      phoneScreen(); break;
        case Scene::EditAvatar: editAvatar(); break;
        case Scene::PickPlayers: pickPlayers(); break;
        }
        ui_.end();

        drawToast(dt);
        if (fade_ > 0) { DrawRectangle(0, 0, VW, VH, ColorAlpha(BLACK, fade_)); fade_ = (std::max)(0.f, fade_ - dt * 3.f); }
        // Oyun oynanirken imlec gorunmesin; menulerde ve oyun sonu ekraninda gorunsun
        if (scene_ != Scene::Playing || (current_ && current_->finished())) ui_.drawCursor();

        if (backPressed() && !escHandled_) {
            if (scene_ == Scene::Playing) go(Scene::Dashboard);
            else if (scene_ == Scene::Dashboard && tab_ != Tab::Home) tab_ = Tab::Home;
            else if (scene_ != Scene::Dashboard && s_.setupDone) go(Scene::Dashboard);
        }
    }

private:
    // ---------------- ortak ----------------
    void go(Scene s) {
        scene_ = s; fade_ = 1.f;
        if (s != Scene::Playing && s != Scene::PickPlayers && multiOn_) { tracker_.setMultiplayer(false); multiOn_ = false; }
    }
    void toast(const std::string& msg) { toast_ = msg; toastTime_ = 2.6f; }

    void drawToast(float dt) {
        if (toastTime_ <= 0) return;
        toastTime_ -= dt;
        float a = (std::min)(1.f, toastTime_ * 3.f);
        float w = textWidth(f_.regular, toast_, 24) + 60;
        Rectangle r = { VW / 2.f - w / 2, VH - 110.f, w, 56 };
        DrawRectangleRec(r, ColorAlpha(accent_, 0.95f * a));
        textCenter(f_.regular, toast_, VW / 2.f, r.y + 14, 24, ColorAlpha(WHITE, a));
    }

    void background() {
        DrawRectangleGradientV(0, 0, VW, VH, { 24, 24, 28, 255 }, { 8, 8, 10, 255 });
    }

    void header() {
        // Sol ust: profil rozeti ve ad
        DrawRectangle(40, 26, 46, 46, accent_);
        drawIcon(Icon::Avatar, { 63, 49 }, 30, WHITE);
        text(f_.regular, s_.name, 98, 34, 26, { 230, 230, 235, 255 });
        // Sag ust: Ataby + KINEXT logosu (beyaz)
        if (logo_.id != 0) {
            // Karakterli logo: kafa ustten, ayak alttan tasar; harflerin goze carpan boyu ~34 px olsun
            float h = 50, w = h * logo_.width / static_cast<float>(logo_.height);
            DrawTexturePro(logo_, { 0, 0, static_cast<float>(logo_.width), static_cast<float>(logo_.height) },
                           { VW - 40 - w, 22, w, h }, { 0, 0 }, 0, WHITE);
        } else {
            text(f_.bold, "KINEXT", VW - 40 - textWidth(f_.bold, "KINEXT", 34), 30, 34, WHITE);
        }
    }

    // Oyuncunun canli maskotu (yoksa el sallayan varsayilan durus)
    void liveAvatar(Rectangle r, float torso) {
        float cx = r.x + r.width / 2, hipY = r.y + r.height * 0.62f;
        Skeleton b = body_.valid ? fitBody(body_, cx, hipY, torso, false) : idleBody(cx, hipY, torso, time_);
        drawAvatar(b, s_.avatar, accent_);
    }

    std::string cameraLabel() const {
        if (phoneActive_) return T("Telefon (", "Phone (") + shortUrl(phoneUrlNow_) + ")";
        return (camIndex_ >= 0 && camIndex_ < static_cast<int>(cameraNames_.size())) ? cameraNames_[camIndex_] : "-";
    }
    static std::string shortUrl(std::string u) {
        if (u.rfind("http://", 0) == 0) u = u.substr(7);
        auto sl = u.find('/');
        return sl == std::string::npos ? u : u.substr(0, sl);
    }

    void statusBar() {
        std::string cam = cameraLabel();
        std::string st = trackerOk_
            ? T("Kamera: ", "Camera: ") + cam + "   ·   " + std::to_string(static_cast<int>(fps_)) + " FPS   ·   " + backend_
            : T("Hareket takibi başlatılamadı: ", "Motion tracking could not start: ") + translateError(tracker_.error());
        text(f_.regular, st, 40, VH - 44, 18, trackerOk_ ? Color{ 140, 140, 150, 255 } : Color{ 255, 120, 110, 255 });
        std::string hint = body_.valid ? T("Elini kaldır ve bir kutunun üstünde tut", "Raise your hand and hold it over a tile") : T("Kameranın önüne geç", "Step in front of the camera");
        text(f_.regular, hint, VW - 40 - textWidth(f_.regular, hint, 18), VH - 44, 18, { 140, 140, 150, 255 });
    }

    void startGame(const std::string& id) {
        auto it = games_.find(id);
        if (it == games_.end()) { toast(T("Bu oyun yakında geliyor!", "This game is coming soon!")); return; }
        current_ = it->second.get();
        currentId_ = id;
        // iki kisilik oynanabiliyorsa ya da bot zorlugu varsa once secim ekrani (oyuncu sayisi + zorluk)
        const bool turns = current_->takesTurns();
        const bool two = current_->supportsTwoPlayers() && (turns || tracker_.multiplayerAvailable());
        if (two || current_->hasLevels()) {
            if (two && !turns) { tracker_.setMultiplayer(true); multiOn_ = true; }   // secim ekraninda kac kisi gorundugu yazilsin
            go(Scene::PickPlayers);
            return;
        }
        beginGame(1);
    }
    void beginGame(int players, int level = -1) {
        players_ = players;
        if (level >= 0) { current_->setLevel(level); s_.level = level; }
        if ((players == 1 || current_->takesTurns()) && multiOn_) { tracker_.setMultiplayer(false); multiOn_ = false; }
        current_->setPlayers(players);
        current_->reset();
        resetEngage();
        turnSeen_ = 0;
        saved_ = false;
        s_.lastGame = currentId_;
        s_.save();
        go(Scene::Playing);
    }

    // 1 ya da 2 oyuncu secimi; bot rakibi olan oyunlarda tek kisilik kutular zorluk secer
    void pickPlayers() {
        background();
        const GameInfo* gi = findGame(currentId_);
        const bool levels = current_ && current_->hasLevels();
        const bool two = current_ && current_->supportsTwoPlayers() && (current_->takesTurns() || tracker_.multiplayerAvailable());
        // ust serit: oyunun kapak resmi, altina dogru koyulasir
        if (const Texture2D* art = coverArt(currentId_)) {
            drawArtFill(*art, { 0, 0, (float)VW, 250 });
            DrawRectangleGradientV(0, 120, VW, 130, { 0, 0, 0, 0 }, { 0, 0, 0, 200 });
        }
        textCenterShadow(f_.bold, gi ? gi->title() : "", VW / 2.f, 150, 54, WHITE);
        textCenter(f_.regular, levels ? T("Kaç kişi oynayacaksınız? Tek başınaysan rakibini seç", "How many players? Playing alone? Pick your opponent")
                                      : T("Kaç kişi oynayacaksınız?", "How many players?"), VW / 2.f, 212, 24, { 225, 230, 240, 255 });

        struct Opt { int players, level; };
        std::vector<Opt> opts;
        if (levels) for (int l = 0; l < 3; ++l) opts.push_back({ 1, l });
        else opts.push_back({ 1, -1 });
        if (two) opts.push_back({ 2, -1 });
        const int n = static_cast<int>(opts.size());
        const float gap = 26, w = n >= 4 ? 262.f : n == 3 ? 300.f : 360.f, h = 250, x0 = VW / 2.f - (n * w + (n - 1) * gap) / 2;
        const Color levelCol[3] = { { 60, 180, 110, 255 }, { 40, 140, 220, 255 }, { 220, 75, 65, 255 } };
        for (int i = 0; i < n; ++i) {
            const Opt o = opts[i];
            Rectangle r = { x0 + i * (w + gap), 262, w, h };
            const bool hover = ui_.hovered(r);
            Color col = o.players == 2 ? Color{ 150, 80, 210, 255 } : o.level >= 0 ? levelCol[o.level] : accent_;
            drawTile(f_, r, col, "", Icon::None, hover || (o.level >= 0 && o.level == s_.level && o.players == 1));
            for (int k = 0; k < o.players; ++k) {   // oyuncu simgeleri
                float cx = r.x + r.width / 2 + (o.players == 2 ? (k == 0 ? -52.f : 52.f) : 0.f);
                DrawCircleV({ cx, r.y + 70 }, 30, WHITE);
                DrawRectangleRounded({ cx - 40, r.y + 106, 80, 66 }, 0.6f, 10, WHITE);
            }
            if (o.players == 1 && o.level >= 0) {
                // rakip zorlugu: dolu noktalar
                for (int d = 0; d < 3; ++d)
                    DrawCircleV({ r.x + r.width / 2 + (d - 1) * 30, r.y + 188 }, 9, d <= o.level ? WHITE : Color{ 255, 255, 255, 70 });
                const char* lv[3][2] = { { "Kolay", "Easy" }, { "Orta", "Normal" }, { "Zor", "Hard" } };
                textCenter(f_.bold, std::string(T("1 Oyuncu · ", "1 Player · ")) + T(lv[o.level][0], lv[o.level][1]), r.x + r.width / 2, r.y + h - 40, 27, WHITE);
            } else {
                textCenter(f_.bold, o.players == 1 ? T("1 Oyuncu", "1 Player") : T("2 Oyuncu", "2 Players"), r.x + r.width / 2, r.y + h - 56, 34, WHITE);
            }
            if (ui_.select("pp" + std::to_string(o.players) + "_" + std::to_string(o.level), r)) beginGame(o.players, o.level);
        }
        Color ok = { 120, 220, 120, 255 }, dim = { 170, 170, 180, 255 };
        if (two && current_->takesTurns()) {
            textCenter(f_.regular, T("Sırayla oynanır: sırası gelen kameranın önüne geçip kollarını yana açar", "Players take turns: whoever's turn it is steps in and spreads their arms"), VW / 2.f, 560, 22, dim);
        } else if (two) {
            std::string seen = playerCount_ >= 2 ? T("Kamerada 2 kişi görüyorum", "I can see 2 people")
                             : playerCount_ == 1 ? T("Kamerada 1 kişi görüyorum: ikinci oyuncu kadraja girsin", "I can see 1 person: the second player should step in")
                                                 : T("Kimseyi göremiyorum", "I can't see anyone");
            textCenter(f_.regular, seen, VW / 2.f, 545, 24, playerCount_ >= 2 ? ok : dim);
            textCenter(f_.regular, T("İki kişi yan yana durun, kameradan biraz uzaklaşın", "Stand side by side, a bit further from the camera"), VW / 2.f, 581, 20, dim);
        }
        Rectangle back = { 40, 540, 200, 70 };
        drawTile(f_, back, { 70, 70, 78, 255 }, "", Icon::None, ui_.hovered(back));
        textCenter(f_.regular, T("Geri", "Back"), back.x + back.width / 2, back.y + 18, 26, WHITE);
        if (ui_.select("pp_back", back) || backPressed()) go(Scene::Dashboard);
        // klavye: 1 2 3 = tek kisilik kolay/orta/zor (ya da 1 / 2 oyuncu)
        for (int i = 0; i < n && i < 4; ++i)
            if (IsKeyPressed(KEY_ONE + i)) beginGame(opts[i].players, opts[i].level);
        statusBar();
    }

    // ---------------- ilk kurulum: renk ve maskot ----------------
    void pickLanguage() {
        background();
        textCenter(f_.light, "Dil seç  ·  Choose your language  ·  Sprache  ·  Langue  ·  Idioma  ·  Язык", VW / 2.f, 100, 40, WHITE);
        const float w = 380, h = 200, gx = 36, gy = 32;
        const float x0 = VW / 2.f - (3 * w + 2 * gx) / 2, y0 = 200;
        for (int i = 0; i < LANG_COUNT; ++i) {
            const LangInfo& li = langInfo(i);
            Rectangle r = { x0 + (i % 3) * (w + gx), y0 + (i / 3) * (h + gy), w, h };
            bool hover = ui_.hovered(r);
            DrawRectangleRec(r, hover ? lighten(ACCENTS[0].color, 0.12f) : ACCENTS[0].color);
            textCenter(f_.light, li.name, r.x + w / 2, r.y + 50, 56, WHITE);
            textCenter(f_.regular, li.sub, r.x + w / 2, r.y + 140, 22, { 225, 230, 240, 255 });
            if (hover || i == s_.lang) DrawRectangleLinesEx({ r.x - 3, r.y - 3, w + 6, h + 6 }, 3, WHITE);
            if (ui_.select(std::string("lang") + std::to_string(i), r)) {
                s_.lang = i;
                setLang(i);
                s_.save();
                go(s_.setupDone ? Scene::Dashboard : Scene::PickColor);
            }
        }
        statusBar();
    }

    void pickColor() {
        background();
        textCenter(f_.light, s_.setupDone ? T("Vurgu rengini seç", "Choose your accent color") : T("Hoş geldin! Önce rengini seç", "Welcome! First, pick your color"), VW / 2.f, 70, 56, WHITE);
        textCenter(f_.regular, T("Kutular ve menüler bu renge bürünecek", "Tiles and menus will take on this color"), VW / 2.f, 150, 24, { 170, 170, 180, 255 });
        const float sz = 170, gap = 18;
        const float x0 = (VW - (5 * sz + 4 * gap)) / 2;
        for (int i = 0; i < ACCENT_COUNT; ++i) {
            Rectangle r = { x0 + (i % 5) * (sz + gap), 220 + (i / 5) * (sz + gap), sz, sz };
            bool hover = ui_.hovered(r);
            drawTile(f_, r, ACCENTS[i].color, ACCENTS[i].name(), Icon::None, hover || i == s_.accent, 22);
            if (ui_.select("color" + std::to_string(i), r)) {
                s_.accent = i;
                s_.save();
                go(s_.setupDone ? Scene::Dashboard : Scene::PickAvatar);
            }
        }
        statusBar();
    }

    // ---------------- kendi karakterleri ----------------
    // Kayitli karakter adini listedeki siraya cevir (karakter eklenip cikinca numaralar kayabilir)
    void resolveAvatar() {
        if (!s_.avatarName.empty()) {
            int i = CharacterLibrary::get().indexOf(s_.avatarName);
            s_.avatar = i >= 0 ? AVATAR_COUNT + i : 0;
            if (i < 0) s_.avatarName.clear();
        } else if (s_.avatar >= AVATAR_COUNT && s_.avatar != AVATAR_HUMAN) s_.avatar = 0;
    }
    void updateCharacters(float dt) {
        // Pencereye surukle-birak: karakter klasorunu iceri al
        if (IsFileDropped()) {
            FilePathList files = LoadDroppedFiles();
            std::string added;
            for (unsigned i = 0; i < files.count && added.empty(); ++i) added = CharacterLibrary::get().import(files.paths[i]);
            UnloadDroppedFiles(files);
            if (added.empty()) toast(T("Karakter bulunamadı: içinde head.png / torso.png olan bir klasör bırak", "No character found: drop a folder with head.png / torso.png"));
            else {
                CharacterLibrary::get().refresh();
                resolveAvatar();
                int i = CharacterLibrary::get().indexOf(added);
                if (i < 0) for (int k = 0; k < CharacterLibrary::get().count(); ++k) if (std::filesystem::path(CharacterLibrary::get().list()[k].dir).filename().string() == added) i = k;
                if (i >= 0) { s_.avatar = AVATAR_COUNT + i; s_.avatarName = CharacterLibrary::get().list()[i].name; s_.save(); }
                toast(std::string(T("Karakter eklendi: ", "Character added: ")) + avatarName(s_.avatar));
            }
        }
        // Klasorler arada bir kontrol edilir: yeni karakter otomatik gelir
        charScan_ -= dt;
        if (charScan_ <= 0) {
            charScan_ = scene_ == Scene::PickAvatar ? 1.f : 4.f;
            if (scene_ != Scene::Playing && CharacterLibrary::get().refresh()) resolveAvatar();
        }
    }

public:
    // Ana cizimden once: menulerde gorunecek insan avatarinin 3D onizlemesi
    void prerender() {
        if (scene_ == Scene::Playing) return;
        bool needed = scene_ == Scene::EditAvatar || scene_ == Scene::PickAvatar || s_.avatar == AVATAR_HUMAN;
        if (!needed) return;
        Skeleton norm = body_.valid ? body_ : Skeleton{};
        AvatarPreview::get().setIdleAnim(scene_ == Scene::EditAvatar ? "Waving" : "Idle_A");
        AvatarPreview::get().render(norm, time_, scene_ == Scene::EditAvatar ? editYaw_ : 0.f);
    }
private:

    // ---------------- avatar editoru ----------------
    void editAvatar() {
        using namespace avatarcfg;
        background();
        text(f_.light, T("Avatarını oluştur", "Create your avatar"), 40, 26, 46, WHITE);
        Config& C = player();
        // sol: buyuk onizleme (yavasca saga sola doner)
        editYaw_ = std::sin(time_ * 0.6f) * 0.45f;
        DrawRectangleRounded({ 30, 96, 430, 560 }, 0.04f, 8, { 255, 255, 255, 18 });
        DrawEllipse(245, 610, 140, 22, { 0, 0, 0, 70 });
        AvatarPreview::get().drawFit({ 30, 90, 430, 560 });
        // orta: kategoriler
        static const char* catTr[] = { "Karakter", "Başlık", "Pelerin", "Boy" };
        static const char* catEn[] = { "Character", "Headgear", "Cape", "Height" };
        for (int i = 0; i < F_COUNT; ++i) {
            Rectangle r = { 486, 96.f + i * 62, 210, 54 };
            bool sel = i == editCat_, hover = ui_.hovered(r);
            DrawRectangleRec(r, sel ? accent_ : hover ? Color{ 70, 70, 80, 255 } : Color{ 45, 45, 54, 255 });
            text(f_.regular, T(catTr[i], catEn[i]), r.x + 14, r.y + 14, 24, WHITE);
            if (ui_.select("cat" + std::to_string(i), r, 0.6f)) editCat_ = i;
        }
        const int f = std::clamp(editCat_, 0, F_COUNT - 1), n = optionCount(f);
        const float ox = 720, oy = 96;
        static const char* ynTr[] = { "Yok", "Var" };
        static const char* ynEn[] = { "Off", "On" };
        static const char* hTr[] = { "Tıknaz", "Orta", "Uzun" };
        static const char* hEn[] = { "Short", "Medium", "Tall" };
        for (int i = 0; i < n; ++i) {
            Rectangle r = { ox + (i % 3) * 172, oy + (i / 3) * 124, 160, 112 };
            bool sel = C.v[f] == i, hover = ui_.hovered(r);
            DrawRectangleRec(r, sel ? accent_ : hover ? Color{ 80, 80, 90, 255 } : Color{ 55, 55, 64, 255 });
            std::string name;
            if (f == F_CHAR) { const auto& L = CharacterModels::list(); name = i < static_cast<int>(L.size()) ? T(L[i].tr, L[i].en) : "?"; }
            else if (f == F_HEIGHT) name = T(hTr[i], hEn[i]);
            else name = T(ynTr[i], ynEn[i]);
            textCenter(f_.bold, name, r.x + r.width / 2, r.y + 40, 26, WHITE);
            if (sel) DrawRectangleLinesEx({ r.x - 3, r.y - 3, r.width + 6, r.height + 6 }, 3, WHITE);
            if (ui_.select("opt" + std::to_string(f) + "_" + std::to_string(i), r, 0.6f)) { C.v[f] = i; saveLook(); }
        }
        // alt: rastgele ve bitti
        Rectangle rnd = { 720, 566, 250, 90 }, done = { 990, 566, 250, 90 };
        drawTile(f_, rnd, { 70, 70, 80, 255 }, T("Rastgele", "Random"), Icon::Reset, ui_.hovered(rnd));
        drawTile(f_, done, accent_, T("Bitti", "Done"), Icon::Play, ui_.hovered(done));
        if (ui_.select("avatar_random", rnd)) { C.randomize(static_cast<unsigned>(time_ * 1000)); saveLook(); }
        if (ui_.select("avatar_done", done)) {
            s_.avatar = AVATAR_HUMAN; s_.avatarName.clear();
            bool firstRun = !s_.setupDone;
            s_.setupDone = true;
            saveLook();
            tab_ = firstRun ? Tab::Home : Tab::Settings;
            go(Scene::Dashboard);
            if (firstRun) toast(std::string(T("Hoş geldin ", "Welcome ")) + s_.name + "!");
        }
        statusBar();
    }
    // Belin alti gorunmuyorsa ya da titriyorsa: bacaklari kalcanin altinda duz, ayakta duran poza sabitle
    static bool legsVisible(const Skeleton& b) {
        return b[KneeLeft].state == TrackState::Tracked && b[KneeRight].state == TrackState::Tracked;
    }
    static void lockLegs(Skeleton& b) {
        if (b[ShoulderCenter].state == TrackState::NotTracked) return;
        if (b[HipCenter].state == TrackState::NotTracked) {   // kalca gorunmuyor (masa, yakin durma): omuzlardan tahmin
            float sw = std::fabs(b[ShoulderRight].x - b[ShoulderLeft].x);
            if (sw < 0.02f) return;
            b.joints[HipCenter] = { b[ShoulderCenter].x, b[ShoulderCenter].y + sw * 1.35f, TrackState::Inferred };
        }
        float t = std::hypot(b[ShoulderCenter].x - b[HipCenter].x, b[ShoulderCenter].y - b[HipCenter].y);
        if (t < 0.01f) return;
        float hw = 0.12f * t;   // kalca genisligi (0-1 koordinatlarda yaklasik)
        Joint hips[2] = { HipLeft, HipRight }, knees[2] = { KneeLeft, KneeRight }, ankles[2] = { AnkleLeft, AnkleRight }, feet[2] = { FootLeft, FootRight };
        for (int s = 0; s < 2; ++s) {
            float side = s == 0 ? -1.f : 1.f;
            float x = b[HipCenter].x + side * hw, y = b[HipCenter].y;
            b.joints[hips[s]] = { x, y, TrackState::Tracked };
            b.joints[knees[s]] = { x, y + 0.75f * t, TrackState::Tracked };
            b.joints[ankles[s]] = { x, y + 1.45f * t, TrackState::Tracked };
            b.joints[feet[s]] = { x + side * 0.02f * t, y + 1.6f * t, TrackState::Tracked };
        }
    }
    void saveLook() { s_.look = avatarcfg::player().save(); s_.save(); }

    void pickAvatar() {
        background();
        textCenter(f_.light, T("Maskotunu seç", "Choose your mascot"), VW / 2.f, 50, 56, WHITE);
        textCenter(f_.regular, T("Oyunlarda kamera görüntüsü yerine bu maskot olarak görüneceksin", "In games you'll appear as this mascot instead of the camera image"), VW / 2.f, 126, 24, { 170, 170, 180, 255 });
        const int total = avatarCount() + 1, perPage = 5;   // 0. kutu: kendi avatarin
        const int pages = (total + perPage - 1) / perPage;
        avatarPage_ = std::clamp(avatarPage_, 0, (std::max)(pages - 1, 0));
        const int first = avatarPage_ * perPage, k = (std::min)(perPage, total - first);
        const float gap = 24, h = 430;
        const float w = (std::min)(300.f, (VW - 160.f - k * gap) / (k + 1));
        const float x0 = (VW - ((k + 1) * w + k * gap)) / 2;
        for (int n = 0; n < k; ++n) {
            int i = first + n == 0 ? AVATAR_HUMAN : first + n - 1;
            Rectangle r = { x0 + n * (w + gap), 180, w, h };
            bool hover = ui_.hovered(r);
            DrawRectangleRec(r, hover ? lighten(accent_, 0.1f) : ColorAlpha(accent_, 0.55f));
            float cx = r.x + w / 2, hipY = r.y + 230;
            Skeleton b = body_.valid ? fitBody(body_, cx, hipY, 70, false) : idleBody(cx, hipY, 70, time_ + i);
            drawAvatar(b, i, accent_);
            DrawRectangle(static_cast<int>(r.x), static_cast<int>(r.y + h - 86), static_cast<int>(w), 86, { 0, 0, 0, 110 });
            text(f_.bold, avatarName(i), r.x + 16, r.y + h - 80, 30, WHITE);
            text(f_.regular, avatarDesc(i), r.x + 16, r.y + h - 40, 18, { 225, 225, 230, 255 });
            if (hover || i == s_.avatar) DrawRectangleLinesEx({ r.x - 3, r.y - 3, w + 6, h + 6 }, 3, WHITE);
            if (i == AVATAR_HUMAN) {   // kendi avatarin: duzenle
                if (ui_.select("avatar_human", r)) go(Scene::EditAvatar);
                text(f_.regular, T("Düzenlemek için seç", "Select to edit"), r.x + 16, r.y + 16, 16, { 230, 230, 240, 255 });
                continue;
            }
            if (ui_.select("avatar" + std::to_string(i), r)) {
                s_.avatar = i;
                s_.avatarName = i >= AVATAR_COUNT ? avatarName(i) : std::string();
                bool firstRun = !s_.setupDone;
                s_.setupDone = true;
                s_.save();
                tab_ = firstRun ? Tab::Home : Tab::Settings;
                go(Scene::Dashboard);
                if (firstRun) toast(std::string(T("Hoş geldin ", "Welcome ")) + s_.name + "!");
            }
        }
        // Kendi karakterini yap: sablon klasorunu ac
        Rectangle add = { x0 + k * (w + gap), 180, w, h };
        bool hover = ui_.hovered(add);
        DrawRectangleRec(add, hover ? Color{ 80, 80, 90, 255 } : Color{ 55, 55, 64, 255 });
        DrawRectangleLinesEx({ add.x + 14, add.y + 14, add.width - 28, 200 }, 3, { 150, 150, 160, 255 });
        textCenter(f_.light, "+", add.x + w / 2, add.y + 60, 110, { 200, 200, 210, 255 });
        text(f_.bold, T("Kendi karakterin", "Your own character"), add.x + 16, add.y + 236, 22, WHITE);
        const char* steps[] = { T("1. Şablon klasörünü aç", "1. Open the template folder"), T("2. Parçaları çiz (PNG)", "2. Draw the parts (PNG)"),
                                T("3. Klasörü bu pencereye", "3. Drag the folder onto"), T("   sürükle bırak", "   this window") };
        for (int i = 0; i < 4; ++i) text(f_.regular, steps[i], add.x + 16, add.y + 274 + i * 26, 17, { 210, 210, 220, 255 });
        if (hover) DrawRectangleLinesEx({ add.x - 3, add.y - 3, w + 6, h + 6 }, 3, WHITE);
        if (ui_.select("avatar_add", add)) openTemplateFolder();
        // sayfalar
        if (pages > 1) {
            Rectangle prev = { 20, 340, 56, 110 }, next = { VW - 76.f, 340, 56, 110 };
            if (avatarPage_ > 0) {
                drawTile(f_, prev, { 70, 70, 78, 255 }, "", Icon::None, ui_.hovered(prev));
                textCenter(f_.light, "<", prev.x + 28, prev.y + 24, 56, WHITE);
                if (ui_.select("avatar_prev", prev)) --avatarPage_;
            }
            if (avatarPage_ < pages - 1) {
                drawTile(f_, next, { 70, 70, 78, 255 }, "", Icon::None, ui_.hovered(next));
                textCenter(f_.light, ">", next.x + 28, next.y + 24, 56, WHITE);
                if (ui_.select("avatar_next", next)) ++avatarPage_;
            }
        }
        statusBar();
    }
    void openTemplateFolder() {
        namespace fs = std::filesystem;
        std::error_code ec;
        // sablonu kullanicinin karakter klasorunun yanina kopyala ki rahatca duzenlensin
        fs::path dst = CharacterLibrary::userDir().parent_path() / "character_template";
        if (!fs::exists(dst, ec)) fs::copy("assets/character_template", dst, fs::copy_options::recursive, ec);
        fs::path open = fs::exists(dst, ec) ? dst : fs::absolute("assets/character_template", ec);
        OpenURL(open.string().c_str());
        toast(T("Şablonu kopyala, parçaları çiz, klasörü buraya sürükle", "Copy the template, draw the parts, drag the folder here"));
    }

    // ---------------- dashboard ----------------
    void dashboard() {
        if (confirmReset_) ui_.setBlocked(true);
        background();
        header();
        tabs();
        switch (tab_) {
        case Tab::Home:     home(); break;
        case Tab::Games:    gamesTab(); break;
        case Tab::Store:    storeTab(); break;
        case Tab::Settings: settingsTab(); break;
        }
        statusBar();
        if (confirmReset_) resetDialog();
    }

    void tabs() {
        const char* names[] = { T("Ana Sayfa", "Home"), T("Oyunlar", "Games"), T("Mağaza", "Store"), T("Ayarlar", "Settings") };
        float x = 40;
        for (int i = 0; i < 4; ++i) {
            float w = textWidth(f_.light, names[i], 42);
            Rectangle r = { x - 8, 88, w + 16, 56 };
            bool sel = static_cast<int>(tab_) == i;
            bool hover = ui_.hovered(r);
            text(f_.light, names[i], x, 92, 42, sel ? WHITE : (hover ? Color{ 200, 200, 205, 255 } : Color{ 255, 255, 255, 80 }));
            if (!sel && ui_.select(std::string("tab") + names[i], r, 0.7f)) tab_ = static_cast<Tab>(i);
            x += w + 44;
        }
    }

    // Oyun kutusu: kapak + alt seritte ad
    bool gameTile(const std::string& id, Rectangle r, const std::string& title, float titleSize, const std::string& sub = "") {
        bool hover = ui_.hovered(r);
        drawCover(id, r, time_, accent_);
        float stripH = sub.empty() ? titleSize + 22 : titleSize + 44;
        DrawRectangle(static_cast<int>(r.x), static_cast<int>(r.y + r.height - stripH), static_cast<int>(r.width), static_cast<int>(stripH), { 0, 0, 0, 150 });
        text(f_.regular, title, r.x + 14, r.y + r.height - stripH + 8, titleSize, WHITE);
        if (!sub.empty()) text(f_.regular, sub, r.x + 14, r.y + r.height - 30, 18, { 210, 210, 215, 255 });
        if (hover) DrawRectangleLinesEx({ r.x - 3, r.y - 3, r.width + 6, r.height + 6 }, 3, WHITE);
        return ui_.select("game_" + id + std::to_string(static_cast<int>(r.x)) + std::to_string(static_cast<int>(r.y)), r);
    }

    std::string bestText(const std::string& id) {
        int b = s_.best.count(id) ? s_.best.at(id) : 0;
        return b > 0 ? T("Rekor: ", "Best: ") + std::to_string(b) : T("Henüz oynanmadı", "Not played yet");
    }

    void home() {
        // Profil kutusu: canli maskot + skorlar
        Rectangle prof = { 40, 170, 210, 430 };
        DrawRectangleRec(prof, accent_);
        liveAvatar({ prof.x, prof.y + 10, prof.width, 260 }, 58);
        text(f_.bold, s_.name, prof.x + 14, prof.y + 300, 26, WHITE);
        text(f_.regular, T("Toplam puan", "Total score"), prof.x + 14, prof.y + 340, 18, { 230, 230, 235, 255 });
        text(f_.bold, std::to_string(s_.total()), prof.x + 14, prof.y + 362, 34, WHITE);

        // Buyuk kutu: son oynanan oyun
        const GameInfo* last = findGame(s_.lastGame);
        if (!last || !last->installed) last = &catalog()[0];
        if (gameTile(last->id, { 266, 170, 560, 315 }, last->title(), 34, T("Devam et  ·  ", "Continue  ·  ") + bestText(last->id))) startGame(last->id);

        // Sag kutular
        Rectangle tGames = { 842, 170, 150, 150 }, tStore = { 842, 335, 150, 150 };
        drawTile(f_, tGames, accent_, T("Oyunlarım", "My games"), Icon::Games, ui_.hovered(tGames));
        if (ui_.select("home_games", tGames)) tab_ = Tab::Games;
        drawTile(f_, tStore, accent_, T("Mağaza", "Store"), Icon::Store, ui_.hovered(tStore));
        if (ui_.select("home_store", tStore)) tab_ = Tab::Store;

        // Alt sira
        Rectangle tSet = { 266, 501, 133, 99 }, tAv = { 414, 501, 133, 99 }, tCam = { 562, 501, 133, 99 };
        drawTile(f_, tSet, accent_, T("Ayarlar", "Settings"), Icon::Settings, ui_.hovered(tSet), 17);
        if (ui_.select("home_settings", tSet)) tab_ = Tab::Settings;
        drawTile(f_, tAv, accent_, T("Maskot", "Mascot"), Icon::Avatar, ui_.hovered(tAv), 17);
        if (ui_.select("home_avatar", tAv)) go(Scene::PickAvatar);
        drawTile(f_, tCam, accent_, T("Kamera", "Camera"), Icon::Camera, ui_.hovered(tCam), 17);
        if (ui_.select("home_cam", tCam)) nextCamera();
        // Diger kurulu oyun
        const GameInfo* other = nullptr;
        for (const auto& g : catalog())
            if (g.installed && last->id != std::string(g.id)) { other = &g; break; }
        if (other && gameTile(other->id, { 710, 501, 282, 99 }, other->title(), 20)) startGame(other->id);

        // One cikanlar (magazadan)
        text(f_.regular, T("ÖNE ÇIKANLAR", "FEATURED"), 1012, 168, 16, { 160, 160, 170, 255 });
        // Once yeni oyunlar (son eklenenler), sonra yakinda gelecekler; ana sayfada zaten gorunenler haric
        std::vector<const GameInfo*> feat;
        for (const char* id : { "aeroroad", "archery", "tabletennis", "bowling", "dodge", "balloon" }) {
            const GameInfo* g = findGame(id);
            if (!g || g == last || g == other) continue;
            feat.push_back(g);
            if (feat.size() == 2) break;
        }
        for (size_t k = 0; k < feat.size(); ++k) {
            const GameInfo& g = *feat[k];
            Rectangle r = { 1012, 196.f + k * 206, 228, 194 };
            if (g.installed) { if (gameTile(g.id, r, g.title(), 22, T("Yeni!  Oyna", "New!  Play"))) startGame(g.id); }
            else if (gameTile(g.id, r, g.title(), 22, T("Yakında", "Coming soon"))) { tab_ = Tab::Store; toast(std::string(g.title()) + T(" yakında geliyor!", " is coming soon!")); }
        }
    }

    // Metro tarzi yuvarlak ok butonu: koyu daire, beyaz cerceve, ortada ok (dir: -1 sol, 1 sag)
    bool arrowButton(const char* id, Vector2 c, int dir) {
        const float R = 26;
        Rectangle hit = { c.x - R - 10, c.y - R - 10, 2 * R + 20, 2 * R + 20 };
        bool hov = ui_.hovered(hit);
        DrawCircleV(c, R, hov ? accent_ : Color{ 32, 54, 82, 235 });
        DrawRing(c, R - 2.5f, R, 0, 360, 48, WHITE);
        float d = static_cast<float>(dir);
        DrawLineEx({ c.x - 9 * d, c.y }, { c.x + 9 * d, c.y }, 3.5f, WHITE);                 // ok govdesi
        DrawLineEx({ c.x + 10 * d, c.y }, { c.x + 1 * d, c.y - 9 }, 3.5f, WHITE);            // ok ucu
        DrawLineEx({ c.x + 10 * d, c.y }, { c.x + 1 * d, c.y + 9 }, 3.5f, WHITE);
        return ui_.select(id, hit);
    }

    void gamesTab() {
        text(f_.regular, T("Yüklü oyunlar", "Installed games"), 40, 168, 22, { 170, 170, 180, 255 });
        std::vector<const GameInfo*> list;
        for (const auto& g : catalog()) if (g.installed) list.push_back(&g);
        const int cols = 3, rowsPer = 2, per = cols * rowsPer;
        const int total = static_cast<int>(list.size()) + 1;            // + "Daha fazla oyun"
        const int pages = (total + per - 1) / per, maxPage = pages - 1;
        // sag/sol: PageUp/PageDown, fare tekerlegi, kumanda LB/RB, ekrandaki yuvarlak oklar
        if (IsKeyPressed(KEY_PAGE_DOWN) || GetMouseWheelMove() < 0 || IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_1)) gamesPage_++;
        if (IsKeyPressed(KEY_PAGE_UP) || GetMouseWheelMove() > 0 || IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1)) gamesPage_--;
        gamesPage_ = std::clamp(gamesPage_, 0, (std::max)(0, maxPage));
        const float x0 = 78;
        for (int i = gamesPage_ * per; i < (std::min)(total, (gamesPage_ + 1) * per); ++i) {
            int k = i - gamesPage_ * per;
            Rectangle r = { x0 + (k % cols) * 380, 206.f + (k / cols) * 220, 360, 200 };
            if (i < static_cast<int>(list.size())) {
                const GameInfo& g = *list[i];
                if (gameTile(g.id, r, g.title(), 28, bestText(g.id))) startGame(g.id);
            } else {
                r.width = 200;
                drawTile(f_, r, ColorAlpha(accent_, 0.6f), T("Daha fazla oyun", "More games"), Icon::Store, ui_.hovered(r));
                if (ui_.select("games_more", r)) tab_ = Tab::Store;
            }
        }
        if (gamesPage_ > 0 && arrowButton("games_left", { 40, 416 }, -1)) gamesPage_--;
        if (gamesPage_ < maxPage && arrowButton("games_right", { x0 + 3 * 380 + 22, 416 }, 1)) gamesPage_++;
        if (pages > 1)   // sayfa noktalari
            for (int p = 0; p < pages; ++p)
                DrawCircleV({ VW / 2.f - (pages - 1) * 12.f + p * 24.f, 648 }, p == gamesPage_ ? 6.f : 4.f, p == gamesPage_ ? WHITE : Color{ 255, 255, 255, 90 });
    }

    void storeTab() {
        text(f_.regular, T("Kinext Mağaza  ·  hareketle oynanan oyunlar", "Kinext Store  ·  games you play with your body"), 40, 168, 22, { 170, 170, 180, 255 });
        int i = 0;
        for (const auto& g : catalog()) {
            Rectangle r = { 40.f + (i % 4) * 300, 206.f + (i / 4) * 222, 280, 200 };
            if (gameTile(g.id, r, g.title(), 22, g.desc())) {
                if (g.installed) startGame(g.id);
                else toast(std::string(g.title()) + T(" yakında geliyor!", " is coming soon!"));
            }
            // Rozet
            const char* badge = g.installed ? T("YÜKLÜ", "INSTALLED") : T("YAKINDA", "SOON");
            float bw = textWidth(f_.bold, badge, 15) + 18;
            DrawRectangleRec({ r.x + r.width - bw - 8, r.y + 8, bw, 26 }, g.installed ? accent_ : Color{ 60, 60, 66, 230 });
            text(f_.bold, badge, r.x + r.width - bw + 1, r.y + 12, 15, WHITE);
            ++i;
        }
    }

    void settingsTab() {
        const float w = 200, h = 140, gap = 18;
        struct Item { const char* id; std::string label; Icon icon; };
        Item items[] = {
            { "set_color", T("Vurgu rengi", "Accent color"), Icon::Color },
            { "set_avatar", T("Maskot", "Mascot"), Icon::Avatar },
            { "set_cam", T("Kamera", "Camera"), Icon::Camera },
            { "set_hand", std::string(T("Kontrol eli: ", "Control hand: ")) + Ui::handModeName(s_.hand), Icon::Hand },
            { "set_cal", T("Kalibrasyon", "Calibration"), Icon::Target },
            { "set_phone", T("Telefon kamerası", "Phone camera"), Icon::Phone },
            { "set_lang", "Dil / Language", Icon::Globe },
            { "set_upper", std::string(T("Oturarak oyna: ", "Seated mode: ")) + (s_.upperOnly ? T("Açık", "On") : T("Kapalı", "Off")), Icon::Avatar },
            { "set_full", IsWindowFullscreen() || IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) ? T("Pencere modu", "Windowed") : T("Tam ekran", "Full screen"), Icon::Play },
            { "set_reset", T("Ayarları sıfırla", "Reset settings"), Icon::Reset },
            { "set_quit", T("Kapat", "Quit"), Icon::Power },
        };
        const int n = static_cast<int>(sizeof(items) / sizeof(items[0]));
        for (int i = 0; i < n; ++i) {
            Rectangle r = { 40 + (i % 4) * (w + gap), 176 + (i / 4) * (h + gap), w, h };
            Color bg = i >= 10 ? Color{ 70, 70, 78, 255 } : accent_;
            drawTile(f_, r, bg, items[i].label, items[i].icon, ui_.hovered(r), 17);
            if (!ui_.select(items[i].id, r)) continue;
            switch (i) {
            case 0: go(Scene::PickColor); break;
            case 1: go(Scene::PickAvatar); break;
            case 2: nextCamera(); break;
            case 3:   // Otomatik -> Sol -> Sag -> Otomatik
                s_.hand = (s_.hand + 1) % 3;
                s_.save();
                toast(std::string(T("Kontrol eli: ", "Control hand: ")) + Ui::handModeName(s_.hand));
                break;
            case 4: startCalibration(); break;
            case 5: go(Scene::Phone); break;
            case 6: go(Scene::PickLanguage); break;
            case 7:
                s_.upperOnly = !s_.upperOnly;
                s_.save();
                toast(s_.upperOnly ? T("Oturarak oynama açık: bacaklar kullanılmıyor", "Seated mode on: legs are not used")
                                   : T("Tüm vücut algılanıyor", "Full body tracking"));
                break;
            case 8: ToggleBorderlessWindowed(); break;
            case 9: confirmReset_ = true; break;
            case 10: s_.save(); quit = true; break;
            }
        }
        // Bilgi (sagda)
        float ix = 40 + 4 * (w + gap) + 10;
        auto info = [&](float y, const std::string& k, const std::string& v) {
            text(f_.regular, k, ix, y, 18, { 140, 140, 150, 255 });
            text(f_.regular, v, ix, y + 22, 21, { 220, 220, 228, 255 });
        };
        info(176, T("Kamera", "Camera"), cameraLabel());
        info(234, T("Vurgu rengi", "Accent color"), ACCENTS[s_.accent].name());
        info(292, T("Maskot", "Mascot"), avatarName(s_.avatar));
        info(350, T("Kontrol eli", "Control hand"), Ui::handModeName(s_.hand));
        info(466, "Dil / Language", langInfo(s_.lang).name);
        info(408, T("Kalibrasyon", "Calibration"), s_.calValid ? std::string(T("Sana özel", "Personal")) : std::string(T("Varsayılan", "Default")));
        text(f_.regular, "Ataby Kinext " KINEXT_VERSION, ix, 600, 18, { 120, 120, 130, 255 });
        text(f_.regular, T("Microsoft ile bağlantılı değildir", "Not affiliated with Microsoft"), ix, 624, 16, { 110, 110, 120, 255 });
    }

    // Sifirlama onay penceresi (arkadaki her sey kilitli)
    void resetDialog() {
        DrawRectangle(0, 0, VW, VH, { 0, 0, 0, 170 });
        Rectangle box = { VW / 2.f - 360, VH / 2.f - 170, 720, 340 };
        DrawRectangleRec(box, { 30, 30, 36, 255 });
        DrawRectangle(static_cast<int>(box.x), static_cast<int>(box.y), static_cast<int>(box.width), 6, accent_);
        textCenter(f_.light, T("Ayarlar sıfırlansın mı?", "Reset all settings?"), VW / 2.f, box.y + 34, 44, WHITE);
        textCenter(f_.regular, T("Vurgu rengi, maskot, kamera, kontrol eli ve", "Your accent color, mascot, camera, control hand and"), VW / 2.f, box.y + 104, 22, { 200, 200, 210, 255 });
        textCenter(f_.regular, T("tüm rekorların silinip ilk kurulum yeniden başlayacak.", "all high scores will be erased and setup will start over."), VW / 2.f, box.y + 134, 22, { 200, 200, 210, 255 });

        ui_.setBlocked(false);
        Rectangle yes = { VW / 2.f - 300, box.y + 210, 280, 84 }, no = { VW / 2.f + 20, box.y + 210, 280, 84 };
        drawTile(f_, yes, { 190, 40, 50, 255 }, "", Icon::None, ui_.hovered(yes));
        textCenter(f_.regular, T("Evet, sıfırla", "Yes, reset"), yes.x + yes.width / 2, yes.y + 26, 28, WHITE);
        drawTile(f_, no, { 70, 70, 78, 255 }, "", Icon::None, ui_.hovered(no));
        textCenter(f_.regular, T("Vazgeç", "Cancel"), no.x + no.width / 2, no.y + 26, 28, WHITE);
        // Yanlislikla sifirlanmasin: "evet" icin daha uzun tutmak gerekir
        if (ui_.select("reset_yes", yes, 1.8f)) {
            confirmReset_ = false;
            s_.reset();
            tracker_.selectCamera(0);
            tab_ = Tab::Home;
            go(Scene::PickColor);
            toast(T("Ayarlar sıfırlandı", "Settings reset"));
        } else if (ui_.select("reset_no", no) || backPressed()) {
            confirmReset_ = false;
        }
    }

    void nextCamera() {
        if (cameraNames_.empty()) { toast(T("Kamera bulunamadı", "No camera found")); return; }
        if (phoneActive_ || s_.usePhone) {   // telefondan bilgisayar kamerasina don
            s_.usePhone = false;
            tracker_.selectCamera(std::clamp(s_.camera, 0, static_cast<int>(cameraNames_.size()) - 1));
            s_.save();
            toast(T("Kamera: ", "Camera: ") + cameraNames_[std::clamp(s_.camera, 0, static_cast<int>(cameraNames_.size()) - 1)]);
            return;
        }
        int n = static_cast<int>(cameraNames_.size());
        int next = ((camIndex_ < 0 ? 0 : camIndex_) + 1) % n;
        tracker_.selectCamera(next);
        s_.camera = next;
        s_.save();
        toast(T("Kamera: ", "Camera: ") + cameraNames_[next]);
    }

    // ---------------- kalibrasyon ----------------
    // 0: vucut kadrajda mi  1: sol-ust nokta  2: sag-alt nokta  3: sonuc
    void startCalibration() { calStep_ = 0; calTimer_ = 0; calHistory_.clear(); calMsg_.clear(); go(Scene::Calibrate); }

    // Elin kalibrasyon icin kullanilacak tarafi (ayara gore; otomatikte o an hangisi yukaridaysa)
    int calibrationSide() const {
        if (s_.hand == 1) return 0;
        if (s_.hand == 2) return 1;
        if (calSideLocked_ >= 0) return calSideLocked_;
        const JointPos& l = body_[HandLeft]; const JointPos& r = body_[HandRight];
        if (l.state == TrackState::NotTracked) return 1;
        if (r.state == TrackState::NotTracked) return 0;
        return l.y < r.y ? 0 : 1;
    }

    void calibrate(float dt) {
        background();
        textCenter(f_.light, T("Kalibrasyon", "Calibration"), VW / 2.f, 40, 52, WHITE);
        // Canli maskot (solda)
        Rectangle stage = { 60, 150, 300, 440 };
        DrawRectangleRec(stage, ColorAlpha(accent_, 0.25f));
        liveAvatar({ stage.x, stage.y + 40, stage.width, 330 }, 80);

        const float tx = 420;   // yazi sutunu
        auto line = [&](float y, const std::string& t, Color c = { 220, 220, 228, 255 }, float size = 26) { text(f_.regular, t, tx, y, size, c); };
        Color ok = { 120, 220, 120, 255 }, wait = { 150, 150, 160, 255 };

        if (calStep_ == 0) {
            bool bodyOk = body_.valid;
            bool headOk = bodyOk && body_[Head].state != TrackState::NotTracked;
            bool feetOk = bodyOk && (body_[AnkleLeft].state == TrackState::Tracked || body_[AnkleRight].state == TrackState::Tracked);
            line(160, T("1. Kameranın önüne geç", "1. Step in front of the camera"), WHITE, 32);
            line(206, T("Başından ayaklarına kadar görünecek kadar geride dur.", "Stand back far enough to be seen from head to toe."));
            line(258, std::string(bodyOk ? "●  " : "○  ") + T("Gövde", "Body"), bodyOk ? ok : wait);
            line(294, std::string(headOk ? "●  " : "○  ") + T("Baş", "Head"), headOk ? ok : wait);
            line(330, std::string(feetOk ? "●  " : "○  ") + T("Ayaklar", "Feet") + (feetOk ? "" : T("  (önerilir, şart değil)", "  (recommended, not required)")), feetOk ? ok : wait);
            calTimer_ = (bodyOk && headOk) ? calTimer_ + dt : 0;
            if (calTimer_ > 0) {
                DrawRectangleRec({ tx, 390, 500, 10 }, { 60, 60, 66, 255 });
                DrawRectangleRec({ tx, 390, 500 * std::clamp(calTimer_ / 1.5f, 0.f, 1.f), 10 }, accent_);
            }
            if (calTimer_ >= 1.5f) { calStep_ = 1; calTimer_ = 0; calHistory_.clear(); calSideLocked_ = -1; }
        } else if (calStep_ == 1 || calStep_ == 2) {
            bool tl = calStep_ == 1;
            line(160, tl ? T("2. Sol üst köşe", "2. Top-left corner") : T("3. Sağ alt köşe", "3. Bottom-right corner"), WHITE, 32);
            line(206, std::string(T("Kontrol elini (", "Reach with your control hand (")) + (s_.hand == 1 ? T("sol el", "left hand") : s_.hand == 2 ? T("sağ el", "right hand") : T("hangisi rahatsa", "either hand")) + T(") rahatça uzanabildiğin", ") as far as"));
            line(240, tl ? T("en sol üst noktaya götür ve orada tut.", "you comfortably can to the top-left, then hold.") : T("en sağ alt noktaya götür ve orada tut.", "you comfortably can to the bottom-right, then hold."));
            line(274, T("Zorlama: burası imlecin ekranın köşesine ulaşacağı yer olacak.", "Don't strain: this is where the cursor will reach the screen corner."), { 160, 160, 170, 255 }, 20);
            // Hedef koseyi goster
            Vector2 corner = tl ? Vector2{ 70, 70 } : Vector2{ VW - 70.f, VH - 70.f };
            float pulse = 0.5f + 0.5f * std::sin(time_ * 5.f);
            DrawRing(corner, 34, 42 + pulse * 6, 0, 360, 48, accent_);
            drawIcon(Icon::Target, corner, 44, WHITE);

            int side = calibrationSide();
            const JointPos& hand = body_[side == 0 ? HandLeft : HandRight];
            bool handOk = body_.valid && hand.state != TrackState::NotTracked;
            if (handOk) {
                Vector2 rel = Ui::handRel(body_, side);
                calHistory_.push_back({ time_, rel });
                while (!calHistory_.empty() && time_ - calHistory_.front().t > 0.8f) calHistory_.erase(calHistory_.begin());
                // El sabit mi? (son 0.8 sn deki oynama govde boyunun %13 unden az)
                float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
                for (const auto& h : calHistory_) { minx = (std::min)(minx, h.rel.x); maxx = (std::max)(maxx, h.rel.x); miny = (std::min)(miny, h.rel.y); maxy = (std::max)(maxy, h.rel.y); }
                bool still = calHistory_.size() > 5 && (maxx - minx) < 0.13f && (maxy - miny) < 0.13f;
                // Yonu de kontrol et: sol-ust icin el omzun ustunde/yaninda olmali
                bool plausible = tl ? rel.y < 0.4f : rel.y > -0.6f;
                calTimer_ = (still && plausible) ? calTimer_ + dt : 0;
                if (calTimer_ > 0 && s_.hand == 0) calSideLocked_ = side;   // otomatikte olcumu baslatan eli kilitle
                // Elin nerede oldugunu gosteren nokta + ilerleme halkasi
                Vector2 dot = { std::clamp(0.5f + rel.x / 3.f, 0.03f, 0.97f) * VW, std::clamp(0.5f + rel.y / 2.4f, 0.05f, 0.95f) * VH };
                Ui::drawHandShape(dot, 1.f, ColorAlpha(WHITE, 0.85f), side == 0);
                if (calTimer_ > 0) DrawRing(dot, 40, 46, -90, -90 + 360 * std::clamp(calTimer_ / 1.2f, 0.f, 1.f), 48, WHITE);
                if (calTimer_ >= 1.2f) {
                    Vector2 avg{};
                    for (const auto& h : calHistory_) { avg.x += h.rel.x; avg.y += h.rel.y; }
                    avg.x /= calHistory_.size(); avg.y /= calHistory_.size();
                    if (tl) { calTL_ = avg; calStep_ = 2; }
                    else    { calBR_ = avg; finishCalibration(side); }
                    calTimer_ = 0; calHistory_.clear();
                }
            } else {
                calTimer_ = 0;
                line(330, T("Elini göremiyorum, kaldır.", "I can't see your hand, raise it."), { 255, 170, 90, 255 });
            }
        } else {
            // Sonuc
            bool good = calMsg_.empty();
            line(160, good ? T("Kalibrasyon tamam!", "Calibration complete!") : T("Tekrar deneyelim", "Let's try again"), good ? ok : Color{ 255, 140, 110, 255 }, 32);
            if (good) {
                line(206, T("İmleç artık senin hareket alanına göre ayarlı.", "The cursor is now tuned to your range of motion."));
                line(240, T("Elini kaldırıp köşelere ulaşabildiğini dene.", "Raise your hand and check that you can reach the corners."), { 160, 160, 170, 255 }, 22);
            } else {
                line(206, calMsg_);
            }
        }

        // Alt butonlar
        Rectangle back = { tx, 520, 230, 70 }, redo = { tx + 250, 520, 230, 70 }, def = { tx + 500, 520, 300, 70 };
        drawTile(f_, back, calStep_ == 3 ? accent_ : Color{ 70, 70, 78, 255 }, "", Icon::None, ui_.hovered(back));
        textCenter(f_.regular, calStep_ == 3 ? T("Bitti", "Done") : T("Vazgeç", "Cancel"), back.x + back.width / 2, back.y + 20, 26, WHITE);
        if (ui_.select("cal_back", back)) { tab_ = Tab::Settings; go(Scene::Dashboard); }
        if (calStep_ == 3) {
            drawTile(f_, redo, { 70, 70, 78, 255 }, "", Icon::None, ui_.hovered(redo));
            textCenter(f_.regular, T("Tekrar", "Again"), redo.x + redo.width / 2, redo.y + 20, 26, WHITE);
            if (ui_.select("cal_redo", redo)) startCalibration();
        }
        if (s_.calValid) {
            Rectangle d = calStep_ == 3 ? def : redo;
            drawTile(f_, d, { 70, 70, 78, 255 }, "", Icon::None, ui_.hovered(d));
            textCenter(f_.regular, T("Varsayılana dön", "Use default"), d.x + d.width / 2, d.y + 20, 26, WHITE);
            if (ui_.select("cal_default", d)) {
                s_.calValid = false; s_.save();
                toast(T("Kalibrasyon kaldırıldı, varsayılan alan kullanılıyor", "Calibration removed, using the default area"));
                tab_ = Tab::Settings; go(Scene::Dashboard);
            }
        }
        statusBar();
    }

    void finishCalibration(int side) {
        // Olcum mantikli mi? Alan cok kucukse ya da koseler ters secildiyse tekrar istenir
        float w = calBR_.x - calTL_.x, h = calBR_.y - calTL_.y;
        calStep_ = 3;
        if (w < 0.45f || h < 0.35f) {
            calMsg_ = w < 0.45f ? T("Sol ve sağ nokta birbirine çok yakın, elini daha geniş aç.", "The left and right points are too close; move your hand further apart.") : T("Üst ve alt nokta birbirine çok yakın, elini daha çok yukarı-aşağı götür.", "The top and bottom points are too close; move your hand further up and down.");
            return;
        }
        calMsg_.clear();
        s_.calValid = true; s_.calSide = side;
        s_.calTLx = calTL_.x; s_.calTLy = calTL_.y; s_.calBRx = calBR_.x; s_.calBRy = calBR_.y;
        s_.save();
    }

    // ---------------- telefon kamerasi ----------------
    void phoneScreen() {
        background();
        textCenter(f_.light, T("Telefon kamerası", "Phone camera"), VW / 2.f, 40, 52, WHITE);
        const float x = 60;
        Color dim = { 170, 170, 180, 255 };

        // Kinext Camera uygulamasi: telefonda bu 6 haneli kodu gir (ayni Wi-Fi)
        if (phoneApp_) {
            text(f_.bold, T("Kinext Camera bağlı: ", "Kinext Camera connected: ") + phoneUrlNow_ + "   ·   " +
                 std::to_string(static_cast<int>(fps_)) + " FPS", x, 96, 22, { 120, 220, 120, 255 });
        } else {
            std::string code = s_.phoneCode.size() == 6 ? s_.phoneCode.substr(0, 3) + " " + s_.phoneCode.substr(3) : s_.phoneCode;
            text(f_.bold, T("En kolayı: Kinext Camera uygulamasında bu kodu gir  ", "Easiest: enter this code in the Kinext Camera app  "), x, 96, 22, accent_);
            float cw = textWidth(f_.bold, T("En kolayı: Kinext Camera uygulamasında bu kodu gir  ", "Easiest: enter this code in the Kinext Camera app  "), 22);
            text(f_.bold, code, x + cw, 92, 30, WHITE);
        }

        text(f_.bold, T("Başka yol: Telefonu webcam gibi kullanan uygulama", "Alternative: An app that turns your phone into a webcam"), x, 140, 24, WHITE);
        text(f_.regular, T("Windows Telefon Bağlantısı, DroidCam ya da Iriun telefonunu bilgisayarda normal bir", "Windows Phone Link, DroidCam or Iriun make your phone show up as a regular webcam"), x, 176, 20, dim);
        text(f_.regular, T("webcam gibi gösterir. Kurduktan sonra Ayarlar → Kamera ile seçmen yeterli.", "on your PC. After installing, just pick it in Settings → Camera."), x, 202, 20, dim);

        // Kinext Camera durumu (IP ile baglanma kaldirildi: sadece kod)
        float sy = 280;
        text(f_.bold, T("Kinext Camera nasıl bağlanır?", "How to connect Kinext Camera"), x, sy - 20, 24, WHITE);
        text(f_.regular, T("1. Telefona Kinext Camera'yı kur ve aç.  2. Telefon ve bilgisayar aynı Wi-Fi'da olsun.", "1. Install and open Kinext Camera.  2. Keep the phone and PC on the same Wi-Fi."), x, sy + 16, 20, dim);
        text(f_.regular, T("3. Yukarıdaki 6 haneli kodu uygulamaya gir. Bağlantı kendiliğinden kurulur.", "3. Enter the 6-digit code above in the app. It connects by itself."), x, sy + 42, 20, dim);

        // Canli onizleme: maskot hareket ediyorsa goruntu geliyor demektir
        Rectangle stage = { 960, 140, 260, 360 };
        DrawRectangleRec(stage, ColorAlpha(accent_, 0.25f));
        liveAvatar({ stage.x, stage.y + 30, stage.width, 280 }, 64);
        textCenter(f_.regular, body_.valid ? T("Seni görüyorum", "I can see you") : T("Seni göremiyorum", "I can't see you"), stage.x + stage.width / 2, stage.y + stage.height - 34, 20, body_.valid ? Color{ 120, 220, 120, 255 } : dim);

        Rectangle back = { x, 540, 230, 70 }, pc = { x + 250, 540, 360, 70 };
        drawTile(f_, back, { 70, 70, 78, 255 }, "", Icon::None, ui_.hovered(back));
        textCenter(f_.regular, T("Geri", "Back"), back.x + back.width / 2, back.y + 20, 26, WHITE);
        if (ui_.select("phone_back", back)) { tab_ = Tab::Settings; go(Scene::Dashboard); }
        if (phoneActive_ || s_.usePhone) {
            drawTile(f_, pc, { 70, 70, 78, 255 }, "", Icon::None, ui_.hovered(pc));
            textCenter(f_.regular, T("Bilgisayar kamerasına dön", "Switch back to PC camera"), pc.x + pc.width / 2, pc.y + 20, 26, WHITE);
            if (ui_.select("phone_pc", pc)) nextCamera();
        }
        statusBar();
    }
    static std::string MjpegLabel(const std::string& in) { return in.empty() ? "-" : in; }

    // ---------------- oyun ----------------
    // Oyuna katilma: kamerada biri gorunse bile oyun, o kisi kollarini yana acip (T pozu)
    // bir an tutana kadar onu oyuncu saymaz. Oyuncu kameradan uzun sure cikarsa tekrar istenir.
    static bool isTPose(const Skeleton& s) {
        const auto& j = s.joints;
        for (Joint k : { ShoulderLeft, ShoulderRight, ElbowLeft, ElbowRight, WristLeft, WristRight })
            if (j[k].state == TrackState::NotTracked) return false;
        const float sw = std::fabs(j[ShoulderLeft].x - j[ShoulderRight].x);
        if (sw < 0.02f) return false;
        float torso = std::fabs(j[ShoulderCenter].y - j[HipCenter].y);
        if (torso < 0.05f) torso = sw * 1.4f;
        auto arm = [&](Joint sh, Joint el, Joint wr, Joint other) {
            const float out = j[sh].x > j[other].x ? 1.f : -1.f;   // omzun disari yonu
            const float wx = (j[wr].x - j[sh].x) * out, wy = std::fabs(j[wr].y - j[sh].y);
            const float ex = (j[el].x - j[sh].x) * out, ey = std::fabs(j[el].y - j[sh].y);
            return wx > sw * 0.9f && wy < torso * 0.35f && ex > sw * 0.35f && ey < torso * 0.3f;
        };
        return arm(ShoulderLeft, ElbowLeft, WristLeft, ShoulderRight) && arm(ShoulderRight, ElbowRight, WristRight, ShoulderLeft);
    }
    void resetEngage() { for (int k = 0; k < 2; ++k) { engaged_[k] = false; holdT_[k] = 0; lostT_[k] = 0; } }
    void updateEngage(float dt, int need) {
        const Skeleton* src[2] = { &body_, &body2_ };
        for (int k = 0; k < need; ++k) {
            if (!src[k]->valid) {
                holdT_[k] = 0;
                if ((lostT_[k] += dt) > 2.5f) engaged_[k] = false;
                continue;
            }
            lostT_[k] = 0;
            if (engaged_[k]) continue;
            holdT_[k] = isTPose(*src[k]) ? holdT_[k] + dt : (std::max)(0.f, holdT_[k] - dt * 2.f);
            if (holdT_[k] >= ENGAGE_HOLD) engaged_[k] = true;
        }
    }
    // Kollari yana acik basit bir insan simgesi
    static void drawTPoseIcon(Vector2 c, float s, Color col) {
        const float t = s * 0.07f;
        DrawCircleV({ c.x, c.y - s * 0.38f }, s * 0.11f, col);
        DrawLineEx({ c.x, c.y - s * 0.26f }, { c.x, c.y + s * 0.12f }, t, col);
        DrawLineEx({ c.x - s * 0.42f, c.y - s * 0.2f }, { c.x + s * 0.42f, c.y - s * 0.2f }, t, col);
        DrawLineEx({ c.x, c.y + s * 0.12f }, { c.x - s * 0.17f, c.y + s * 0.48f }, t, col);
        DrawLineEx({ c.x, c.y + s * 0.12f }, { c.x + s * 0.17f, c.y + s * 0.48f }, t, col);
    }
    void drawEngagePrompt(int need, int turnOf = 0) {
        const float w = need == 2 ? 820.f : 560.f, h = 330.f, x = VW / 2.f - w / 2, y = VH / 2.f - h / 2;
        DrawRectangle(0, 0, VW, VH, { 0, 0, 0, 90 });
        DrawRectangleRounded({ x, y, w, h }, 0.12f, 12, { 12, 22, 40, 255 });
        DrawRectangleRoundedLinesEx({ x, y, w, h }, 0.12f, 12, 3, ColorAlpha(accent_, 0.9f));
        textCenter(f_.bold, turnOf == 1 ? T("Sıra: 1. Oyuncu", "Player 1's turn") : turnOf == 2 ? T("Sıra: 2. Oyuncu", "Player 2's turn") : T("Kollarını yana aç", "Spread your arms"),
                   VW / 2.f, y + 22, 44, turnOf == 2 ? Color{ 120, 200, 255, 255 } : turnOf == 1 ? Color{ 255, 215, 80, 255 } : WHITE);
        textCenter(f_.regular, turnOf ? T("Kameranın önüne geç, kollarını yana açıp biraz bekle", "Step in front of the camera and hold your arms out to the sides") : need == 2 ? T("İki oyuncu da kollarını yana açıp biraz beklesin", "Both players: hold your arms out to the sides")
                                         : T("Oyuna katılmak için kollarını yana açıp biraz bekle", "Hold your arms out to the sides to join"),
                   VW / 2.f, y + 76, 24, { 200, 215, 235, 255 });
        const Skeleton* src[2] = { &body_, &body2_ };
        for (int k = 0; k < need; ++k) {
            const float cx = need == 2 ? VW / 2.f + (k == 0 ? -w / 4 : w / 4) : VW / 2.f, cy = y + 196;
            const bool done = engaged_[k];
            const float p = done ? 1.f : std::clamp(holdT_[k] / ENGAGE_HOLD, 0.f, 1.f);
            Color col = done ? Color{ 110, 235, 140, 255 } : src[k]->valid ? WHITE : Color{ 120, 130, 150, 255 };
            // nefes alir gibi hafifce buyuyup kuculen simge; tutarken etrafinda dolan halka
            const float pulse = done ? 1.f : 1.f + 0.04f * std::sin(time_ * 4.f);
            drawTPoseIcon({ cx, cy }, 105 * pulse, col);
            DrawRing({ cx, cy - 8 }, 68, 75, -90, -90 + 360 * p, 48, ColorAlpha(col, 0.9f));
            std::string label = need == 2 ? (k == 0 ? T("1. Oyuncu (sol)", "Player 1 (left)") : T("2. Oyuncu (sağ)", "Player 2 (right)")) : "";
            std::string state = done ? T("Hazır!", "Ready!") : !src[k]->valid ? T("Görünmüyor", "Not visible") : "";
            if (!label.empty()) textCenter(f_.regular, label, cx, y + h - 64, 22, { 220, 225, 235, 255 });
            if (!state.empty()) textCenter(f_.bold, state, cx, y + h - 36, 22, col);
        }
    }

    void playing(float dt) {
        if (!current_) { go(Scene::Dashboard); return; }
        const bool turns = players_ == 2 && current_->takesTurns();
        const int need = players_ == 2 && !turns ? 2 : 1;
        // sira degisti: yeni oyuncu kollarini yana acip devralmali
        if (turns && current_->turnPlayer() != turnSeen_) { turnSeen_ = current_->turnPlayer(); engaged_[0] = false; holdT_[0] = 0; }
        if (!turns) turnSeen_ = 0;
        updateEngage(dt, need);
        static const Skeleton none{};
        const Skeleton& b1 = engaged_[0] ? body_ : none;
        const Skeleton& b2 = need == 2 && engaged_[1] ? body2_ : none;
        GameContext ctx{ f_, ui_, accent_, s_.avatar, dt, b1, time_, s_.hand, need == 2 ? &b2 : &body2_, players_, s_.upperOnly };
        GameAction a = current_->frame(ctx);
        bool waiting = false;
        for (int k = 0; k < need; ++k) waiting |= !engaged_[k];
        if (waiting && !current_->finished()) drawEngagePrompt(need, turns ? current_->turnPlayer() + 1 : 0);
        if (current_->finished() && !saved_) { s_.save(); saved_ = true; }
        if (a == GameAction::Restart) { current_->reset(); saved_ = false; }
        if (a == GameAction::Exit) go(Scene::Dashboard);
    }

    Fonts& f_;
    Settings& s_;
    Tracker& tracker_;
    bool trackerOk_;
    Texture2D logo_;
    Ui ui_;
    Scene scene_ = Scene::Dashboard;
    Tab tab_ = Tab::Home;
    std::map<std::string, std::unique_ptr<Game>> games_;
    Game* current_ = nullptr;
    std::string currentId_;
    bool saved_ = false, confirmReset_ = false, escHandled_ = false;
    std::vector<std::string> cameraNames_;
    Skeleton body_, body2_;
    int players_ = 1, playerCount_ = 0;
    // oyuna katilma (T pozu)
    static constexpr float ENGAGE_HOLD = 0.7f;
    bool engaged_[2] = {};
    int turnSeen_ = 0;
    float holdT_[2] = {}, lostT_[2] = {};
    bool multiOn_ = false;
    Color accent_{};
    float time_ = 0, fade_ = 1.f, fps_ = 0, toastTime_ = 0;
    int camIndex_ = -1;
    // telefon kamerasi
    bool phoneApp_ = false;   // iskelet Kinext Camera telefon uygulamasindan geliyor
    bool phoneActive_ = false, phoneConnecting_ = false, phonePending_ = false, phoneEditing_ = false;
    std::string phoneUrlNow_, phoneError_, phoneInput_;
    int gamesPage_ = 0;
    // kalibrasyon
    struct CalSample { float t; Vector2 rel; };
    int calStep_ = 0, calSideLocked_ = -1;
    float calTimer_ = 0;
    std::vector<CalSample> calHistory_;
    Vector2 calTL_{}, calBR_{};
    std::string calMsg_;
    std::string backend_, toast_;
    // avatar editoru
    int editCat_ = 0;
    float editYaw_ = 0;
    // kendi karakterleri
    float charScan_ = 0;
    int avatarPage_ = 0;
};

int main() {
    // Calisma klasoru: exe'nin yani (models/ ve assets/ orada)
    ChangeDirectory(GetApplicationDirectory());

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
    InitWindow(VW, VH, "Ataby Kinext " KINEXT_VERSION);
    if (!IsWindowReady()) {   // ekran karti OpenGL 2.1'i bile desteklemiyor ya da surucu yok
        const char* msg =
            "Ekran kartın Ataby Kinext'i desteklemiyor (OpenGL 2.1 gerekli).\n"
            "Ekran kartı sürücüsünü güncellemeyi dene. Sorun sürerse bu bilgisayarda Ataby Kinext çalışamaz.\n\n"
            "Your graphics card does not support Ataby Kinext (OpenGL 2.1 required).\n"
            "Try updating the graphics driver. If the problem continues, Ataby Kinext can't run on this PC.";
#ifdef _WIN32
        MessageBoxW(nullptr,
            L"Ekran kart\u0131n Ataby Kinext'i desteklemiyor (OpenGL 2.1 gerekli).\n"
            L"Ekran kart\u0131 s\u00fcr\u00fcc\u00fcs\u00fcn\u00fc g\u00fcncellemeyi dene. Sorun s\u00fcrerse bu bilgisayarda Ataby Kinext \u00e7al\u0131\u015famaz.\n\n"
            L"Your graphics card does not support Ataby Kinext (OpenGL 2.1 required).\n"
            L"Try updating the graphics driver. If the problem continues, Ataby Kinext can't run on this PC.",
            L"Ataby Kinext", 0x10 /* MB_ICONERROR */);
#endif
        std::fprintf(stderr, "%s\n", msg);
        return 1;
    }
    SetWindowMinSize(640, 360);
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);   // ESC pencereyi kapatmasin, menude geri gitsin
    if (FileExists("assets/kinext_icon.png")) {   // pencere ikonu (sol ust kose, Alt+Tab)
        Image icon = LoadImage("assets/kinext_icon.png");
        ImageFormat(&icon, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        SetWindowIcon(icon);
        UnloadImage(icon);
    }

    Fonts fonts;
    fonts.load();
    Texture2D logo{};
    if (FileExists("assets/kinext_logo_white.png")) {
        logo = LoadTexture("assets/kinext_logo_white.png");
        SetTextureFilter(logo, TEXTURE_FILTER_BILINEAR);
    }
    Ui::buildHandTexture();
    // Kenar yumusatma: sahne 2 kat cozunurlukte cizilip pencereye kucultulur (super ornekleme)
    const float SS = 2.f;
    r3d::superSample() = SS;
    RenderTexture2D target = LoadRenderTexture(static_cast<int>(VW * SS), static_cast<int>(VH * SS));
    SetTextureFilter(target.texture, TEXTURE_FILTER_BILINEAR);

    Settings settings;
    settings.load();

    Tracker tracker;
    // Takip modeli: RTMPose (en hassas) > MoveNet Thunder > MoveNet Lightning
    std::string model = FileExists("models/rtmpose_m.onnx") ? "models/rtmpose_m.onnx"
                      : FileExists("models/movenet_thunder.onnx") ? "models/movenet_thunder.onnx" : "models/movenet_lightning.onnx";
    // Kinext Camera telefon uygulamasi icin 6 haneli eslesme kodu: bir kez uretilir, ayarlarda kalir
    if (settings.phoneCode.size() != 6) {
        std::random_device rd;
        settings.phoneCode = std::to_string(100000 + rd() % 900000);
        settings.save();
    }
    bool trackerOk = tracker.start(model, settings.camera);
    tracker.setPhoneCode(settings.phoneCode);

    // 3D karakter modelleri: pencere acilir acilmaz, cizimden once yukle
    BeginDrawing();
    ClearBackground({ 16, 16, 20, 255 });
    {
        float k = (std::min)(GetScreenWidth() / static_cast<float>(VW), GetScreenHeight() / static_cast<float>(VH));
        const char* msg = settings.lang == LANG_EN ? "Loading..." : "Yükleniyor...";
        Vector2 sz = MeasureTextEx(fonts.light, msg, 40 * k, 0);
        DrawTextEx(fonts.light, msg, { (GetScreenWidth() - sz.x) / 2, (GetScreenHeight() - sz.y) / 2 }, 40 * k, 0, WHITE);
    }
    EndDrawing();
    CharacterModels::get().preload();

    App app(fonts, settings, tracker, trackerOk, logo);

    while (!WindowShouldClose() && !app.quit) {
        if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
        // F10: kayit modu (oyun ekrani + kamera, iki ayri video). Klasor: Videolar/Ataby Kinext
        if (IsKeyPressed(KEY_F10)) {
            if (recorder().active()) {
                recorder().stop();
                SetWindowTitle("Ataby Kinext " KINEXT_VERSION);
                app.notify(std::string(T("Kayıt kaydedildi: ", "Recording saved: ")) + recorder().lastFolder());
            } else {
                const char* home = std::getenv("USERPROFILE");
                if (!home) home = std::getenv("HOME");
                std::string dir = std::string(home ? home : ".") + "/Videos/Ataby Kinext";
                recorder().start(dir);
                SetWindowTitle("\u25CF REC  Ataby Kinext " KINEXT_VERSION);
                app.notify(T("Kayıt başladı (durdurmak için F10)", "Recording started (F10 to stop)"));
            }
        }

        // Sanal 1280x720 ekrani pencereye sigdir (kenarlarda siyah bant)
        float scale = (std::min)(GetScreenWidth() / static_cast<float>(VW), GetScreenHeight() / static_cast<float>(VH));
        float ox = (GetScreenWidth() - VW * scale) / 2, oy = (GetScreenHeight() - VH * scale) / 2;
        SetMouseOffset(static_cast<int>(-ox), static_cast<int>(-oy));
        SetMouseScale(1 / scale, 1 / scale);

        app.prerender();   // avatar onizlemesi kendi dokusuna (ana cizimden once)
        BeginTextureMode(target);
        ClearBackground(BLACK);
        rlScalef(SS, SS, 1.f);   // 1280x720 sanal koordinatlar 2 kat dokuya
        app.frame((std::min)(GetFrameTime(), 0.1f));
        EndTextureMode();
        if (recorder().wantsGameFrame()) {   // kayit: ekrandaki goruntu (bildirim yazilari dahil)
            Image shot = LoadImageFromTexture(target.texture);
            recorder().pushGame(static_cast<const unsigned char*>(shot.data), shot.width, shot.height, true);
            UnloadImage(shot);
        }

        BeginDrawing();
        ClearBackground(BLACK);
        DrawTexturePro(target.texture, { 0, 0, static_cast<float>(target.texture.width), -static_cast<float>(target.texture.height) },
                       { ox, oy, VW * scale, VH * scale }, { 0, 0 }, 0, WHITE);
        EndDrawing();
    }

    recorder().stop();
    settings.save();
    tracker.stop();
    UnloadRenderTexture(target);
    if (logo.id != 0) UnloadTexture(logo);
    CloseWindow();
    return 0;
}
