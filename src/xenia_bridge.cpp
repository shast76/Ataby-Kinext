#include "xenia_bridge.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <chrono>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {
struct Packet {
    char magic[4];
    uint32_t version;
    uint32_t tracked;
    float joints[JOINT_COUNT][3];
    uint8_t state[JOINT_COUNT];
};
static_assert(sizeof(Packet) == 272, "paket boyutu Xenia tarafiyla ayni olmali");
}

XeniaBridge::~XeniaBridge() {
#ifdef _WIN32
    if (sock_ != ~0ull) closesocket(static_cast<SOCKET>(sock_));
#else
    if (sock_ != ~0ull) close(static_cast<int>(sock_));
#endif
}

bool XeniaBridge::open() {
    if (sock_ != ~0ull) return true;
    if (failed_) return false;
#ifdef _WIN32
    static bool wsa = [] { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d) == 0; }();
    if (!wsa) { failed_ = true; return false; }
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) { failed_ = true; return false; }
    u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
    sock_ = static_cast<unsigned long long>(s);
#else
    int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s < 0) { failed_ = true; return false; }
    sock_ = static_cast<unsigned long long>(s);
#endif
    return true;
}

void XeniaBridge::send(const Skeleton& in, float aspect) {
    if (!open()) return;
    // Kisa kayiplarda (oyuncu bir an kadrajdan tasti, model kacirdi) son iskeleti ~0.7 sn daha
    // gonder: oyun "pozu tut" gibi sayaclari sifirlamasin. Gercek Kinect de kisa kayiplari tolere eder.
    static Skeleton last{};
    static auto lastT = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    if (in.valid) { last = in; lastT = now; }
    const Skeleton& body = (!in.valid && last.valid && now - lastT < std::chrono::milliseconds(700)) ? last : in;
    Packet p{};
    std::memcpy(p.magic, "KNXT", 4);
    p.version = 1;
    p.tracked = body.valid ? 1u : 0u;
    if (body.valid) {
        // Gercek Kinect'in "ideal oyuncusu" gibi yerlestir: sensor ~0.8 m yukarida, oyuncu 2.4 m
        // uzakta, kalca kamera hizasinin ~0.1 m ustunde. Olcek govde boyundan (omuz-kalca ~0.5 m).
        // Boylece webcam'e cok yakin dursan bile oyun seni oyun alaninda gorur.
        float t = (std::max)(body.torso(), 0.03f);
        const float s = 0.5f / t;                       // goruntu yuksekligi birimi -> metre
        const JointPos& hip = body.joints[0];
        for (int j = 0; j < JOINT_COUNT; ++j) {
            const JointPos& q = body.joints[j];
            // x: sensorun solu (= oyuncunun sagi), y yukari, z uzaklik
            p.joints[j][0] = (q.x - 0.5f) * aspect * s;
            p.joints[j][1] = 0.1f - (q.y - hip.y) * s;
            p.joints[j][2] = 2.4f;
            p.state[j] = static_cast<uint8_t>(q.state);
        }
        // Gercek Kinect bacaklari hep "izleniyor" verir; webcam'de gorunmeyen bacaklari kalcaya
        // gore uydur ki oyun iskeleti eksik/kirpilmis sayip reddetmesin.
        const float hx = p.joints[0][0], hy = p.joints[0][1];
        const float legs[8][3] = {{-0.1f, -0.05f, 0}, {-0.1f, -0.48f, 0}, {-0.1f, -0.88f, 0}, {-0.1f, -0.93f, -0.1f},
                                  { 0.1f, -0.05f, 0}, { 0.1f, -0.48f, 0}, { 0.1f, -0.88f, 0}, { 0.1f, -0.93f, -0.1f}};
        for (int k = 0; k < 8; ++k) {
            const int j = 12 + k;
            if (p.state[j] != 2) {
                p.joints[j][0] = hx + legs[k][0];
                p.joints[j][1] = hy + legs[k][1];
                p.joints[j][2] = 2.4f + legs[k][2];
            }
        }
        // Webcam'de kaldirilan el genelde goruntunun ustunden tasar ya da tam uzanmis gorunmez;
        // Kinect'te "el kaldirma" elin basin belirgin ustunde olmasi demek. Omuz ustundeki
        // el/bilek yuksekligini abart ki oyun hareketi kesin gorsun.
        const float sh = p.joints[2][1];
        for (int j : {6, 7, 10, 11}) {
            if (p.joints[j][1] > sh) p.joints[j][1] = sh + (p.joints[j][1] - sh) * 1.8f;
        }
        for (int j = 0; j < JOINT_COUNT; ++j) p.state[j] = 2;   // hepsi "tracked"
    }
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(27015);
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#ifdef _WIN32
    sendto(static_cast<SOCKET>(sock_), reinterpret_cast<const char*>(&p), sizeof(p), 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
#else
    sendto(static_cast<int>(sock_), &p, sizeof(p), 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
#endif
}
