// Kinext 1.0 - ONNX Runtime ile MoveNet poz tahmini
#pragma once
#include "skeleton.hpp"
#include <onnxruntime_cxx_api.h>
#include <opencv2/core.hpp>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

// Desteklenen modeller (girise/cikisa bakarak kendisi anlar):
//   - MoveNet Lightning/Thunder: tek kisilik, kare bolge, cikis [1,1,17,3]
//   - RTMPose (SimCC, ornek: rtmpose_m.onnx 256x192): daha hassas; kisinin kutusunu onceki kareden alir,
//     kisi kaybolunca ilk bulma isini yanindaki MoveNet modeli (detector) yapar.
class PoseEstimator {
public:
    PoseEstimator(const std::filesystem::path& modelPath, bool useGpu, const std::filesystem::path& detectorPath = {});
    // BGR kamera karesinden 17 nokta (piksel koordinati) cikarir
    bool estimate(const cv::Mat& bgr, Keypoints& out);
    const std::string& backend() const { return backend_; }

private:
    Ort::Env env_{ ORT_LOGGING_LEVEL_WARNING, "Kinext" };
    Ort::Session session_{ nullptr };
    std::string inputName_, outputName_, backend_ = "CPU";
    int inputSize_ = 192;
    ONNXTensorElementDataType inputType_ = ONNX_TENSOR_ELEMENT_DATA_TYPE_INT32;
    bool nchw_ = false;
    // Kisiye odakli kirpma: onceki karede kisinin bulundugu kare bolge (goruntu pikseli)
    cv::Rect2f crop_;
    bool hasCrop_ = false;
    void updateCrop(const Keypoints& kp, int imgW, int imgH);

    // RTMPose
    bool rtm_ = false;
    int rtmW_ = 192, rtmH_ = 256;
    std::string outYName_;
    cv::Rect2f box_;
    bool hasBox_ = false;
    std::unique_ptr<PoseEstimator> detector_;
    bool estimateRtm(const cv::Mat& bgr, Keypoints& out);
    bool boxFromKeypoints(const Keypoints& kp, int imgW, int imgH);

    std::vector<int32_t> bufI_;
    std::vector<float> bufF_;
    std::vector<uint8_t> bufU8_;
};

// Cok kisilik MoveNet (MultiPose Lightning): tek karede 6 kisiye kadar; iki kisilik mod icin
struct PersonPose { Keypoints kp{}; float score = 0; };
class MultiPoseEstimator {
public:
    MultiPoseEstimator(const std::filesystem::path& modelPath, bool useGpu);
    // Bulunan kisiler (guvene gore buyukten kucuge), nokta koordinatlari goruntu pikseli
    bool estimate(const cv::Mat& bgr, std::vector<PersonPose>& out);
    const std::string& backend() const { return backend_; }

private:
    Ort::Env env_{ ORT_LOGGING_LEVEL_WARNING, "KinextMulti" };
    Ort::Session session_{ nullptr };
    std::string inputName_, outputName_, backend_ = "CPU";
    ONNXTensorElementDataType inputType_ = ONNX_TENSOR_ELEMENT_DATA_TYPE_INT32;
    std::vector<int32_t> bufI_;
    std::vector<float> bufF_;
    std::vector<uint8_t> bufU8_;
};
