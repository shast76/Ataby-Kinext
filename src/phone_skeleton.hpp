#pragma once
// "Kinext Camera" phone app receiver: the phone runs the pose model itself and sends only the
// 17 body keypoints over Wi-Fi (UDP port 27016), so the PC/Xbox does not need to run a model at all.
//
// Pairing: Kinext shows a 6-digit code. The app broadcasts "KNXD?<code>" to port 27016; only the
// Kinext showing that code answers "KNXD!<pc name>", and from then on it accepts KNXP packets only
// from that phone. So two PCs on one Wi-Fi never mix up phones.
// (Kept in its own .cpp: winsock and raylib/windows.h clash in one file.)
#include "skeleton.hpp"
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

class PhoneSkeletonReceiver {
public:
    static constexpr int Port = 27016;

    PhoneSkeletonReceiver() = default;
    ~PhoneSkeletonReceiver();
    bool start();          // opens the socket and the listening thread; false if the port is busy
    void stop();
    void setCode(const std::string& code);   // 6 digits; changing it unpairs the current phone

    // Latest keypoints if a packet arrived in the last maxAgeMs. kp is in pixels of a w x h image
    // (the phone camera's own frame, not mirrored, like a webcam).
    bool latest(Keypoints& kp, int& w, int& h, unsigned& seq, int maxAgeMs = 400) const;
    bool active(int maxAgeMs = 1000) const;
    std::string phoneName() const;    // name the app sent ("Galaxy S25 FE"), empty if none
    float fps() const { return fps_.load(); }

private:
    void loop();

    unsigned long long sock_ = ~0ull;
    std::thread thread_;
    std::atomic<bool> run_{ false };
    mutable std::mutex m_;
    Keypoints kp_{};
    int w_ = 0, h_ = 0;
    unsigned seq_ = 0;
    long long lastMs_ = 0;
    std::string name_;
    std::string code_;
    unsigned paired_ = 0;     // IPv4 of the paired phone (network order), 0 = none
    std::atomic<float> fps_{ 0.f };
};
