// Kinext -> Xenia koprusu: iskeleti her karede 127.0.0.1:27015 adresine UDP ile gonderir.
// Xenia tarafindaki Kinect destegi bunu alip Kinect oyunlarinin NuiSkeletonGetNextFrame
// cagrisina verir. Yerel bilgisayar icinde kucuk bir paket (272 bayt); Xenia acik degilse
// paketler sessizce kaybolur. (Uygulama ayri .cpp'de: winsock, raylib ile ayni dosyada cakisir.)
#pragma once
#include "skeleton.hpp"

class XeniaBridge {
public:
    ~XeniaBridge();
    // body: 0-1 arasi aynali iskelet (Kinext). aspect: kamera genislik/yukseklik.
    void send(const Skeleton& body, float aspect = 16.f / 9.f);
private:
    bool open();
    unsigned long long sock_ = ~0ull;
    bool failed_ = false;
};
