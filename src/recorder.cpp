#include "recorder.hpp"
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/videoio.hpp>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <deque>
#include <filesystem>
#include <mutex>
#include <thread>

namespace {
using Clock = std::chrono::steady_clock;
constexpr double FPS = 30.0;

// Tek bir video akisi: kareler kuyruga girer, ayri is parcaciginda yazilir.
// Zaman damgasina gore kare cogaltilir/atlanir: iki dosya ayni sureyi tutar, birbirine senkron kalir.
struct Stream {
    std::string path;
    cv::Size size;
    cv::VideoWriter writer;
    std::deque<std::pair<double, cv::Mat>> q;
    std::mutex m;
    std::condition_variable cv;
    std::thread th;
    std::atomic<bool> run{ false };
    long written = 0;
    cv::Mat last;

    void open(const std::string& p, cv::Size s) {
        path = p; size = s; written = 0; last.release();
        run = true;
        th = std::thread([this] { loop(); });
    }
    void push(double t, cv::Mat&& f) {
        std::lock_guard<std::mutex> l(m);
        if (q.size() > 8) q.pop_front();   // yetisemezse eski kareyi birak (oyun yavaslamasin)
        q.emplace_back(t, std::move(f));
        cv.notify_one();
    }
    void loop() {
        for (;;) {
            std::pair<double, cv::Mat> item;
            {
                std::unique_lock<std::mutex> l(m);
                cv.wait(l, [&] { return !q.empty() || !run; });
                if (q.empty() && !run) break;
                item = std::move(q.front()); q.pop_front();
            }
            cv::Mat f;
            if (item.second.size() != size) cv::resize(item.second, f, size, 0, 0, cv::INTER_AREA); else f = item.second;
            if (!writer.isOpened()) {
                writer.open(path, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'), FPS, size, true);
                if (!writer.isOpened()) continue;
            }
            long due = static_cast<long>(item.first * FPS) + 1;
            while (written < due) { writer.write(f); ++written; }   // gecen sure kadar kare
            last = f;
        }
        if (writer.isOpened()) writer.release();
    }
    void close() {
        if (!th.joinable()) return;
        { std::lock_guard<std::mutex> l(m); run = false; }
        cv.notify_one();
        th.join();
    }
};
}

struct Recorder::Impl {
    std::atomic<bool> on{ false };
    Clock::time_point t0;
    Stream game, cam;
    std::string folder;
    double lastGame = -1;
    std::mutex camMx;
    bool camOpened = false;
};

Recorder::Recorder() : impl_(new Impl) {}
Recorder::~Recorder() { stop(); }

Recorder& recorder() { static Recorder r; return r; }

bool Recorder::start(const std::string& folder) {
    stop();
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(folder), ec);
    std::time_t now = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M-%S", std::localtime(&now));
    std::string base = folder + "/" + stamp;
    impl_->folder = folder;
    impl_->t0 = Clock::now();
    impl_->lastGame = -1;
    impl_->game.open(base + "_game.avi", cv::Size(1920, 1080));
    impl_->camOpened = false;
    impl_->cam.path = base + "_camera.avi";
    impl_->on = true;
    return true;
}

void Recorder::stop() {
    if (!impl_->on) return;
    impl_->on = false;
    impl_->game.close();
    std::lock_guard<std::mutex> l(impl_->camMx);
    impl_->cam.close();
}

bool Recorder::active() const { return impl_->on; }
std::string Recorder::lastFolder() const { return impl_->folder; }

bool Recorder::wantsGameFrame() {
    if (!impl_->on) return false;
    double t = std::chrono::duration<double>(Clock::now() - impl_->t0).count();
    return impl_->lastGame < 0 || t - impl_->lastGame >= 1.0 / FPS - 0.002;
}

void Recorder::pushGame(const unsigned char* rgba, int w, int h, bool flipY) {
    if (!impl_->on || !rgba || w <= 0 || h <= 0) return;
    double t = std::chrono::duration<double>(Clock::now() - impl_->t0).count();
    impl_->lastGame = t;
    cv::Mat src(h, w, CV_8UC4, const_cast<unsigned char*>(rgba));
    cv::Mat bgr;
    cv::cvtColor(src, bgr, cv::COLOR_RGBA2BGR);
    if (flipY) cv::flip(bgr, bgr, 0);
    impl_->game.push(t, std::move(bgr));
}

void Recorder::pushCamera(const unsigned char* bgr, int w, int h, size_t step) {
    if (!impl_->on || !bgr || w <= 0 || h <= 0) return;
    double t = std::chrono::duration<double>(Clock::now() - impl_->t0).count();
    std::lock_guard<std::mutex> l(impl_->camMx);
    if (!impl_->on) return;
    if (!impl_->camOpened) { impl_->cam.open(impl_->cam.path, cv::Size(w, h)); impl_->camOpened = true; }
    cv::Mat f = cv::Mat(h, w, CV_8UC3, const_cast<unsigned char*>(bgr), step).clone();
    impl_->cam.push(t, std::move(f));
}
