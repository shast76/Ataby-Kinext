#include "phone_skeleton.hpp"
#include <chrono>
#include <cstdint>
#include <cstring>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace {
// Must match the Android/iOS app (little-endian; both phones and PCs are little-endian).
#pragma pack(push, 1)
struct KeypointPacket {
    char magic[4];          // "KNXP"
    uint16_t version;       // 1
    uint16_t flags;         // bit 0: a person is visible
    uint32_t seq;
    uint16_t width, height; // camera frame size the coordinates refer to (after rotation)
    float kp[COCO_COUNT][3];   // x, y normalized 0-1 (not mirrored), score 0-1
    char name[32];          // phone model, zero padded
};
#pragma pack(pop)
static_assert(sizeof(KeypointPacket) == 4 + 2 + 2 + 4 + 4 + COCO_COUNT * 12 + 32, "packet layout");

long long nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

#ifdef _WIN32
using sock_t = SOCKET;
void closeSock(unsigned long long s) { closesocket(static_cast<SOCKET>(s)); }
#else
using sock_t = int;
void closeSock(unsigned long long s) { close(static_cast<int>(s)); }
#endif
}

PhoneSkeletonReceiver::~PhoneSkeletonReceiver() { stop(); }

bool PhoneSkeletonReceiver::start() {
    if (run_) return true;
#ifdef _WIN32
    static bool wsa = [] { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d) == 0; }();
    if (!wsa) return false;
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return false;
    DWORD tv = 200;   // ms: lets the thread notice stop()
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
#else
    int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s < 0) return false;
    timeval tv{ 0, 200000 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif
    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&yes), sizeof(yes));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(Port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        closeSock(static_cast<unsigned long long>(s));
        return false;
    }
    sock_ = static_cast<unsigned long long>(s);
    run_ = true;
    thread_ = std::thread([this] { loop(); });
    return true;
}

void PhoneSkeletonReceiver::stop() {
    if (!run_) return;
    run_ = false;
    if (thread_.joinable()) thread_.join();
    if (sock_ != ~0ull) { closeSock(sock_); sock_ = ~0ull; }
}

void PhoneSkeletonReceiver::loop() {
    char buf[1024];
    long long fpsT = nowMs();
    int frames = 0;
    std::string host;
    {
        char hn[128] = {};
        if (gethostname(hn, sizeof(hn) - 1) == 0) host = hn;
        if (host.empty()) host = "Kinext";
    }
    while (run_) {
        sockaddr_in from{};
#ifdef _WIN32
        int fl = sizeof(from);
#else
        socklen_t fl = sizeof(from);
#endif
        int n = static_cast<int>(recvfrom(static_cast<sock_t>(sock_), buf, sizeof(buf), 0,
                                          reinterpret_cast<sockaddr*>(&from), &fl));
        long long t = nowMs();
        if (t - fpsT >= 1000) { fps_ = frames * 1000.f / static_cast<float>(t - fpsT); frames = 0; fpsT = t; }
        if (n <= 0) continue;

        if (n >= 5 && std::memcmp(buf, "KNXD?", 5) == 0) {   // pairing: answer only to our code
            std::string code(buf + 5, buf + n);
            {
                std::lock_guard<std::mutex> lock(m_);
                if (code_.empty() || code != code_) continue;
                paired_ = from.sin_addr.s_addr;
            }
            std::string reply = "KNXD!" + host;
            sendto(static_cast<sock_t>(sock_), reply.data(), static_cast<int>(reply.size()), 0,
                   reinterpret_cast<sockaddr*>(&from), sizeof(from));
            continue;
        }
        if (n != static_cast<int>(sizeof(KeypointPacket)) || std::memcmp(buf, "KNXP", 4) != 0) continue;
        {
            std::lock_guard<std::mutex> lock(m_);
            if (paired_ == 0 || from.sin_addr.s_addr != paired_) continue;   // not our phone
        }
        KeypointPacket p;
        std::memcpy(&p, buf, sizeof(p));
        if (p.version != 1 || p.width == 0 || p.height == 0) continue;
        ++frames;

        std::lock_guard<std::mutex> lock(m_);
        if (static_cast<int>(p.seq - seq_) <= 0 && t - lastMs_ < 2000) continue;   // old/duplicate packet
        w_ = p.width;
        h_ = p.height;
        seq_ = p.seq;
        lastMs_ = t;
        for (int i = 0; i < COCO_COUNT; ++i) {
            bool seen = (p.flags & 1) != 0;
            kp_[i].x = p.kp[i][0] * w_;
            kp_[i].y = p.kp[i][1] * h_;
            kp_[i].score = seen ? p.kp[i][2] : 0.f;
        }
        p.name[sizeof(p.name) - 1] = 0;
        name_ = p.name;
    }
}

void PhoneSkeletonReceiver::setCode(const std::string& code) {
    std::lock_guard<std::mutex> lock(m_);
    if (code == code_) return;
    code_ = code;
    paired_ = 0;
    lastMs_ = 0;
}

bool PhoneSkeletonReceiver::latest(Keypoints& kp, int& w, int& h, unsigned& seq, int maxAgeMs) const {
    std::lock_guard<std::mutex> lock(m_);
    if (lastMs_ == 0 || nowMs() - lastMs_ > maxAgeMs) return false;
    kp = kp_;
    w = w_;
    h = h_;
    seq = seq_;
    return true;
}

bool PhoneSkeletonReceiver::active(int maxAgeMs) const {
    std::lock_guard<std::mutex> lock(m_);
    return lastMs_ != 0 && nowMs() - lastMs_ <= maxAgeMs;
}

std::string PhoneSkeletonReceiver::phoneName() const {
    std::lock_guard<std::mutex> lock(m_);
    return name_;
}
