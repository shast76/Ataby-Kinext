#include "tracker.hpp"
#include "camera.hpp"
#include "pose.hpp"
#include <atomic>
#include <cmath>
#include <filesystem>
#include <chrono>
#include <cstdlib>
#include <mutex>
#include <thread>

struct Tracker::Impl {
    std::unique_ptr<PoseEstimator> pose;
    std::unique_ptr<MultiPoseEstimator> multi;
    std::atomic<bool> wantMulti{ false };
    CameraManager cams;
    std::thread worker;
    std::atomic<bool> run{ false };
    std::atomic<int> requestedCamera{ -1 };
    std::string requestedPhone;          // mutex ile korunur
    bool phoneRequested = false;
    mutable std::mutex mutex;
    TrackerState shared;
    std::string error;

    void loop() {
        SkeletonFilter filter;
        SkeletonFilter pfilter[2];
        float slotX[2] = { -1, -1 };   // oyuncularin onceki kalca konumu (goruntu pikseli); -1: bos
        float slotLost[2] = { 0, 0 };
        std::vector<PersonPose> people;
        cv::Mat frame;
        auto last = std::chrono::steady_clock::now();
        float fps = 0;
        while (run) {
            int req = requestedCamera.exchange(-1);
            if (req >= 0) { cams.open(req); filter.reset(); }

            std::string phoneAddr;
            bool phoneReq = false;
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (phoneRequested) { phoneReq = true; phoneAddr = requestedPhone; phoneRequested = false; shared.phoneConnecting = true; }
            }
            if (phoneReq) {
                bool ok = cams.openPhone(phoneAddr);   // birkac saniye surebilir
                filter.reset();
                std::lock_guard<std::mutex> lock(mutex);
                shared.phoneConnecting = false;
                shared.phoneError = ok ? "" : cams.phoneError();
            }

            if (!cams.read(frame)) {
                if (cams.usingPhone()) {
                    // Telefon baglantisi koptu: bir kez yeniden dene, olmazsa bilgisayar kamerasina don
                    std::string url = cams.phoneUrl(), err = cams.phoneError();
                    if (!cams.openPhone(url)) {
                        cams.closePhone();
                        cams.openFirst(0);
                        std::lock_guard<std::mutex> lock(mutex);
                        shared.phoneError = "Telefon bağlantısı koptu: " + err;
                    }
                    continue;
                }
                if (!cams.next()) std::this_thread::sleep_for(std::chrono::milliseconds(500));
                continue;
            }

            auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(now - last).count();
            last = now;
            if (dt > 0) fps = fps * 0.9f + (1.f / dt) * 0.1f;

            // ---- iki kisilik mod ----
            if (wantMulti && multi) {
                Skeleton out[2];
                int seen = 0;
                try {
                    multi->estimate(frame, people);
                } catch (const std::exception& e) {
                    std::lock_guard<std::mutex> lock(mutex);
                    error = e.what();
                    people.clear();
                }
                // en guvenli 2 kisi; kalca konumuyla onceki karedeki oyuncuya eslenir
                struct Cand { Skeleton sk; float x; };
                std::vector<Cand> cands;
                for (const auto& p : people) {
                    if (cands.size() >= 2) break;
                    Skeleton s = toKinect(p.kp, 0.25f);
                    if (!s.valid) continue;
                    cands.push_back({ s, s[HipCenter].x });
                }
                seen = static_cast<int>(cands.size());
                int assign[2] = { -1, -1 };
                if (cands.size() == 2) {
                    bool keep;
                    if (slotX[0] >= 0 && slotX[1] >= 0) {
                        float same = std::fabs(cands[0].x - slotX[0]) + std::fabs(cands[1].x - slotX[1]);
                        float swap = std::fabs(cands[0].x - slotX[1]) + std::fabs(cands[1].x - slotX[0]);
                        keep = same <= swap;
                    } else keep = cands[0].x > cands[1].x;   // aynali goruntude solda duran = ham goruntude sagda
                    assign[0] = keep ? 0 : 1; assign[1] = keep ? 1 : 0;
                } else if (cands.size() == 1) {
                    // tek kisi: hangi oyuncuya daha yakinsa o (ilk kez ise ekranin hangi yarisinda oldugu)
                    float x = cands[0].x;
                    int slot;
                    if (slotX[0] >= 0 && slotX[1] >= 0) slot = std::fabs(x - slotX[0]) <= std::fabs(x - slotX[1]) ? 0 : 1;
                    else if (slotX[0] >= 0) slot = std::fabs(x - slotX[0]) < frame.cols * 0.25f ? 0 : 1;
                    else if (slotX[1] >= 0) slot = std::fabs(x - slotX[1]) < frame.cols * 0.25f ? 1 : 0;
                    else slot = x > frame.cols * 0.5f ? 0 : 1;
                    assign[slot] = 0;
                }
                for (int s = 0; s < 2; ++s) {
                    Skeleton raw2;
                    if (assign[s] >= 0) { raw2 = cands[assign[s]].sk; slotX[s] = cands[assign[s]].x; slotLost[s] = 0; }
                    else if ((slotLost[s] += dt) > 2.f) slotX[s] = -1;   // 2 sn gorunmezse yeri unutulur
                    Skeleton sk2 = pfilter[s].apply(raw2, dt);
                    const float w = static_cast<float>(frame.cols), h = static_cast<float>(frame.rows);
                    for (auto& j : sk2.joints) { j.x = 1.f - j.x / w; j.y = j.y / h; }
                    out[s] = sk2;
                }
                std::lock_guard<std::mutex> lock(mutex);
                shared.players[0] = out[0]; shared.players[1] = out[1];
                shared.playerCount = seen;
                shared.skeleton = out[0].valid ? out[0] : out[1];
                shared.multiplayer = true;
                shared.running = true;
                shared.fps = fps;
                shared.camIndex = cams.index();
                shared.phone = cams.usingPhone();
                shared.phoneUrl = cams.phoneUrl();
                continue;
            }
            if (slotX[0] >= 0 || slotX[1] >= 0) { slotX[0] = slotX[1] = -1; pfilter[0].reset(); pfilter[1].reset(); }

            Keypoints kp{};
            Skeleton raw;
            try {
                if (pose->estimate(frame, kp)) raw = toKinect(kp);
            } catch (const std::exception& e) {
                std::lock_guard<std::mutex> lock(mutex);
                error = e.what();
            }
            Skeleton sk = filter.apply(raw, dt);

            // 0-1 araligina cevir ve aynala
            Skeleton n = sk;
            const float w = static_cast<float>(frame.cols), h = static_cast<float>(frame.rows);
            for (auto& j : n.joints) { j.x = 1.f - j.x / w; j.y = j.y / h; }

            std::lock_guard<std::mutex> lock(mutex);
            shared.skeleton = n;
            shared.players[0] = n; shared.players[1] = Skeleton{};
            shared.playerCount = n.valid ? 1 : 0;
            shared.multiplayer = false;
            shared.running = true;
            shared.fps = fps;
            shared.camIndex = cams.index();
            shared.phone = cams.usingPhone();
            shared.phoneUrl = cams.phoneUrl();
        }
    }
};

Tracker::Tracker() : impl_(std::make_unique<Impl>()) {}
Tracker::~Tracker() { stop(); }

bool Tracker::start(const std::string& modelPath, int preferredCamera) {
#ifdef _WIN32
    // Media Foundation'in donanim donusumleri bazi kameralarda acilisi saniyelerce dondurur
    _putenv_s("OPENCV_VIDEOIO_MSMF_ENABLE_HW_TRANSFORMS", "0");
#endif
    try {
        // RTMPose icin kisi bulucu: ayni klasordeki MoveNet (once Lightning: hizli)
        auto dir = std::filesystem::path(modelPath).parent_path();
        std::filesystem::path det = dir / "movenet_lightning.onnx";
        if (!std::filesystem::exists(det)) det = dir / "movenet_thunder.onnx";
        impl_->pose = std::make_unique<PoseEstimator>(modelPath, true, det);
    } catch (const std::exception& e) {
        impl_->error = std::string("Model yuklenemedi: ") + e.what();
        return false;
    }
    if (!impl_->cams.openFirst(preferredCamera)) {
        impl_->error = "Kamera bulunamadi";
        return false;
    }
    impl_->shared.backend = impl_->pose->backend();
    // iki kisilik mod icin cok kisilik model (varsa; yoksa iki kisilik mod kapali kalir)
    try {
        std::filesystem::path mp = std::filesystem::path(modelPath).parent_path() / "movenet_multipose.onnx";
        if (std::filesystem::exists(mp)) impl_->multi = std::make_unique<MultiPoseEstimator>(mp, true);
    } catch (const std::exception&) {
        impl_->multi.reset();
    }
    impl_->run = true;
    impl_->worker = std::thread([this] { impl_->loop(); });
    return true;
}

void Tracker::stop() {
    if (!impl_) return;
    impl_->run = false;
    if (impl_->worker.joinable()) impl_->worker.join();
}

TrackerState Tracker::state() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->shared;
}

std::vector<std::string> Tracker::cameraNames() const {
    std::vector<std::string> names;
    // CameraManager adlari olusturuldugunda bir kez alir, sonra degismez
    for (int i = 0; i < impl_->cams.count(); ++i) names.push_back(impl_->cams.name(i));
    return names;
}

void Tracker::selectCamera(int index) { impl_->requestedCamera = index; }

void Tracker::selectPhone(const std::string& address) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->requestedPhone = address;
    impl_->phoneRequested = true;
    impl_->shared.phoneError.clear();
    impl_->shared.phoneConnecting = true;
}

void Tracker::setMultiplayer(bool on) { impl_->wantMulti = on; }
bool Tracker::multiplayerAvailable() const { return impl_->multi != nullptr; }

std::string Tracker::error() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->error;
}
