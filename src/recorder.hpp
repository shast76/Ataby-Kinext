// Ataby Kinext - kayit modu: oyun ekrani ve kamera goruntusu ayni anda, iki ayri video dosyasina
// (tanitim/oynanis videolari icin). Bu baslik OpenCV icermez.
#pragma once
#include <memory>
#include <string>

class Recorder {
public:
    Recorder();
    ~Recorder();
    // <klasor>/<tarih-saat>_game.avi ve _camera.avi dosyalarini acar (30 FPS, MJPEG)
    bool start(const std::string& folder);
    void stop();
    bool active() const;
    std::string lastFolder() const;
    // Oyun karesi: RGBA, satirlar asagidan yukari olabilir (flipY)
    void pushGame(const unsigned char* rgba, int w, int h, bool flipY);
    // Kamera karesi: BGR 8 bit (OpenCV Mat verisi)
    void pushCamera(const unsigned char* bgr, int w, int h, size_t step);
    bool wantsGameFrame();   // 30 FPS sinirina gore yeni oyun karesi gerekli mi
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

Recorder& recorder();   // program genelinde tek kayitci
