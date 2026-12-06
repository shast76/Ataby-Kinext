#include "pose.hpp"
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

#ifdef USE_DIRECTML
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <dml_provider_factory.h>
#endif

PoseEstimator::PoseEstimator(const std::filesystem::path& modelPath, bool useGpu, const std::filesystem::path& detectorPath) {
    Ort::SessionOptions opts;
    opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);

#ifdef USE_DIRECTML
#ifndef NOMINMAX
#define NOMINMAX
#endif
    if (useGpu) {
        try {
            // DirectML: Windows'ta ve Xbox'ta GPU ile calisir
            opts.DisableMemPattern();
            opts.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
            Ort::ThrowOnError(OrtSessionOptionsAppendExecutionProvider_DML(opts, 0));
            backend_ = "DirectML (GPU)";
        } catch (const std::exception& e) {
            std::cerr << "DirectML acilamadi, CPU kullaniliyor: " << e.what() << "\n";
        }
    }
#else
    (void)useGpu;
#endif

    session_ = Ort::Session(env_, modelPath.native().c_str(), opts);

    Ort::AllocatorWithDefaultOptions alloc;
    inputName_ = session_.GetInputNameAllocated(0, alloc).get();
    outputName_ = session_.GetOutputNameAllocated(0, alloc).get();

    auto info = session_.GetInputTypeInfo(0).GetTensorTypeAndShapeInfo();
    inputType_ = info.GetElementType();
    auto shape = info.GetShape();   // [1,192,192,3] (NHWC) ya da [1,3,192,192] (NCHW)

    // RTMPose: iki cikis (simcc_x, simcc_y), giris [N,3,256,192] float
    if (session_.GetOutputCount() >= 2) {
        std::string o2 = session_.GetOutputNameAllocated(1, alloc).get();
        if (outputName_.find("simcc") != std::string::npos || o2.find("simcc") != std::string::npos) {
            rtm_ = true;
            outYName_ = o2;
            if (shape.size() == 4) { if (shape[2] > 0) rtmH_ = static_cast<int>(shape[2]); if (shape[3] > 0) rtmW_ = static_cast<int>(shape[3]); }
            if (!detectorPath.empty() && std::filesystem::exists(detectorPath))
                detector_ = std::make_unique<PoseEstimator>(detectorPath, useGpu);
            std::cout << "Model: RTMPose " << rtmW_ << "x" << rtmH_ << ", " << backend_
                      << (detector_ ? ", kisi bulma: MoveNet" : ", kisi bulma: tum goruntu") << "\n";
            return;
        }
    }
    if (shape.size() != 4) throw std::runtime_error("Beklenmeyen model girisi (4 boyut olmali)");
    nchw_ = (shape[1] == 3);
    int64_t s = nchw_ ? shape[2] : shape[1];
    inputSize_ = s > 0 ? static_cast<int>(s) : 192;   // dinamik boyutsa 192 (Lightning)

    std::cout << "Model: giris '" << inputName_ << "' " << inputSize_ << "x" << inputSize_
              << (nchw_ ? " NCHW" : " NHWC") << ", cikis '" << outputName_ << "', " << backend_ << "\n";
}

bool PoseEstimator::estimate(const cv::Mat& bgr, Keypoints& out) {
    if (bgr.empty()) return false;
    if (rtm_) return estimateRtm(bgr, out);

    // Bakilacak bolge: kisi biliniyorsa onun etrafi, degilse tum goruntu (kare)
    const float fullSide = static_cast<float>((std::max)(bgr.cols, bgr.rows));
    cv::Rect2f region = hasCrop_ ? crop_ : cv::Rect2f(0, 0, fullSide, fullSide);
    const int rs = (std::max)(1, cvRound(region.width));

    // Bolgeyi siyah bir kareye kopyala (goruntu disina tasan kisimlar siyah kalir)
    cv::Mat patch(rs, rs, bgr.type(), cv::Scalar(0, 0, 0));
    cv::Rect src(cvRound(region.x), cvRound(region.y), rs, rs);
    cv::Rect inImg = src & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (inImg.area() <= 0) { hasCrop_ = false; return false; }
    bgr(inImg).copyTo(patch(cv::Rect(inImg.x - src.x, inImg.y - src.y, inImg.width, inImg.height)));

    cv::Mat rgb, resized;
    cv::cvtColor(patch, rgb, cv::COLOR_BGR2RGB);
    cv::resize(rgb, resized, cv::Size(inputSize_, inputSize_), 0, 0, cv::INTER_AREA);

    const size_t n = static_cast<size_t>(inputSize_) * inputSize_ * 3;
    std::array<int64_t, 4> shape = nchw_
        ? std::array<int64_t, 4>{1, 3, inputSize_, inputSize_}
        : std::array<int64_t, 4>{1, inputSize_, inputSize_, 3};
    auto mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

    auto pixel = [&](size_t i) -> uint8_t {
        if (!nchw_) return resized.data[i];
        size_t plane = static_cast<size_t>(inputSize_) * inputSize_;
        size_t c = i / plane, p = i % plane;
        return resized.data[p * 3 + c];
    };

    Ort::Value input{ nullptr };
    switch (inputType_) {
    case ONNX_TENSOR_ELEMENT_DATA_TYPE_INT32:
        bufI_.resize(n);
        for (size_t i = 0; i < n; ++i) bufI_[i] = pixel(i);
        input = Ort::Value::CreateTensor<int32_t>(mem, bufI_.data(), n, shape.data(), 4);
        break;
    case ONNX_TENSOR_ELEMENT_DATA_TYPE_UINT8:
        bufU8_.resize(n);
        for (size_t i = 0; i < n; ++i) bufU8_[i] = pixel(i);
        input = Ort::Value::CreateTensor<uint8_t>(mem, bufU8_.data(), n, shape.data(), 4);
        break;
    case ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT:
        bufF_.resize(n);
        for (size_t i = 0; i < n; ++i) bufF_[i] = static_cast<float>(pixel(i));
        input = Ort::Value::CreateTensor<float>(mem, bufF_.data(), n, shape.data(), 4);
        break;
    default:
        throw std::runtime_error("Desteklenmeyen model giris tipi");
    }

    const char* inNames[] = { inputName_.c_str() };
    const char* outNames[] = { outputName_.c_str() };
    auto outputs = session_.Run(Ort::RunOptions{ nullptr }, inNames, &input, 1, outNames, 1);

    // Cikis: [1,1,17,3] -> (y, x, skor) bolgeye gore 0-1; goruntu pikseline cevir
    const float* d = outputs[0].GetTensorData<float>();
    size_t count = outputs[0].GetTensorTypeAndShapeInfo().GetElementCount();
    if (count < COCO_COUNT * 3) return false;
    for (int i = 0; i < COCO_COUNT; ++i) {
        out[i].y = region.y + d[i * 3 + 0] * region.height;
        out[i].x = region.x + d[i * 3 + 1] * region.width;
        out[i].score = d[i * 3 + 2];
    }

    updateCrop(out, bgr.cols, bgr.rows);
    return true;
}

// Bir sonraki kare icin kisinin etrafinda kare bir bolge belirler (MoveNet'in onerdigi yontem)
void PoseEstimator::updateCrop(const Keypoints& kp, int imgW, int imgH) {
    const float minScore = 0.2f;
    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    int good = 0;
    for (const auto& k : kp) {
        if (k.score < minScore) continue;
        minX = (std::min)(minX, k.x); maxX = (std::max)(maxX, k.x);
        minY = (std::min)(minY, k.y); maxY = (std::max)(maxY, k.y);
        ++good;
    }
    bool torsoOk = kp[L_SHOULDER].score > minScore && kp[R_SHOULDER].score > minScore &&
                   kp[L_HIP].score > minScore && kp[R_HIP].score > minScore;
    if (good < 6 || !torsoOk) { hasCrop_ = false; return; }   // kisi kayboldu: tum goruntuye don

    // Govde boyu: bacaklar gorunmese bile tum vucudu kapsayacak buyuklugu tahmin etmek icin
    float sx = (kp[L_SHOULDER].x + kp[R_SHOULDER].x) / 2, sy = (kp[L_SHOULDER].y + kp[R_SHOULDER].y) / 2;
    float hx = (kp[L_HIP].x + kp[R_HIP].x) / 2,           hy = (kp[L_HIP].y + kp[R_HIP].y) / 2;
    float torso = std::hypot(sx - hx, sy - hy);

    float cx = (minX + maxX) / 2;
    float cy = hy;                                              // merkez: kalca (ust + alt vucut dengeli)
    float half = (std::max)({ (maxX - minX) * 0.5f, (maxY - minY) * 0.5f, torso * 2.3f }) * 1.25f;
    float full = static_cast<float>((std::max)(imgW, imgH));
    half = (std::min)(half, full * 0.5f);

    crop_ = cv::Rect2f(cx - half, cy - half, half * 2, half * 2);
    hasCrop_ = true;
}

// ---------------- RTMPose ----------------
// Kisinin kutusu (goruntu pikseli): noktalarin etrafi, 1.25 pay, model oranina (3:4) genisletilmis
bool PoseEstimator::boxFromKeypoints(const Keypoints& kp, int imgW, int imgH) {
    const float minScore = 0.25f;
    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    int good = 0;
    for (const auto& k : kp) {
        if (k.score < minScore) continue;
        minX = (std::min)(minX, k.x); maxX = (std::max)(maxX, k.x);
        minY = (std::min)(minY, k.y); maxY = (std::max)(maxY, k.y);
        ++good;
    }
    // Iki omuz yeter: kameraya yakin ya da oturarak oynarken kalca gorunmeyebilir, kisi yine de kaybedilmesin
    bool torsoOk = kp[L_SHOULDER].score > minScore && kp[R_SHOULDER].score > minScore;
    if (good < 6 || !torsoOk) { hasBox_ = false; return false; }
    // kollar hizli hareket edebilir: kutu biraz daha genis tutulur (ozellikle yana)
    float cx = (minX + maxX) / 2, cy = (minY + maxY) / 2;
    float w = (maxX - minX) * 1.35f + 20.f, h = (maxY - minY) * 1.25f + 20.f;
    const float aspect = static_cast<float>(rtmW_) / rtmH_;
    if (w / h > aspect) h = w / aspect; else w = h * aspect;
    const float maxH = static_cast<float>(imgH) * 1.6f;
    if (h > maxH) { h = maxH; w = h * aspect; }
    cv::Rect2f nb(cx - w / 2, cy - h / 2, w, h);
    if (hasBox_) {
        // kutu her karede ziplamasin: yumusak takip (buyuk hareketlerde hizli, durgunken sakin)
        float move = std::hypot(nb.x + nb.width / 2 - (box_.x + box_.width / 2), nb.y + nb.height / 2 - (box_.y + box_.height / 2)) / (std::max)(1.f, box_.height);
        float a = std::clamp(0.25f + move * 3.f, 0.25f, 1.f);
        nb = cv::Rect2f(box_.x + (nb.x - box_.x) * a, box_.y + (nb.y - box_.y) * a, box_.width + (nb.width - box_.width) * a, box_.height + (nb.height - box_.height) * a);
    }
    box_ = nb;
    hasBox_ = true;
    (void)imgW;
    return true;
}

bool PoseEstimator::estimateRtm(const cv::Mat& bgr, Keypoints& out) {
    if (!hasBox_) {
        // Kisiyi bul: MoveNet (varsa) ile, yoksa tum goruntuyle bir deneme
        if (detector_) {
            Keypoints dk{};
            if (!detector_->estimate(bgr, dk) || !boxFromKeypoints(dk, bgr.cols, bgr.rows)) return false;
        } else {
            const float aspect = static_cast<float>(rtmW_) / rtmH_;
            float h = static_cast<float>(bgr.rows), w = h * aspect;
            if (w < bgr.cols) { w = static_cast<float>(bgr.cols); h = w / aspect; }
            box_ = cv::Rect2f(bgr.cols / 2.f - w / 2, bgr.rows / 2.f - h / 2, w, h);
        }
    }
    // Kutuyu model girisine (rtmW_ x rtmH_) olcekle; goruntu disi siyah
    const float sx = box_.width / rtmW_, sy = box_.height / rtmH_;
    cv::Mat M = cv::Mat::zeros(2, 3, CV_64F);
    M.at<double>(0, 0) = 1.0 / sx; M.at<double>(0, 2) = -box_.x / sx;
    M.at<double>(1, 1) = 1.0 / sy; M.at<double>(1, 2) = -box_.y / sy;
    cv::Mat patch;
    cv::warpAffine(bgr, patch, M, cv::Size(rtmW_, rtmH_), cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0, 0, 0));

    const size_t plane = static_cast<size_t>(rtmW_) * rtmH_;
    bufF_.resize(plane * 3);
    const float mean[3] = { 123.675f, 116.28f, 103.53f }, stdv[3] = { 58.395f, 57.12f, 57.375f };   // RGB
    for (int y = 0; y < rtmH_; ++y) {
        const uint8_t* row = patch.ptr<uint8_t>(y);
        for (int x = 0; x < rtmW_; ++x) {
            const size_t p = static_cast<size_t>(y) * rtmW_ + x;
            // kare BGR; model RGB bekler
            bufF_[p]             = (row[x * 3 + 2] - mean[0]) / stdv[0];
            bufF_[plane + p]     = (row[x * 3 + 1] - mean[1]) / stdv[1];
            bufF_[2 * plane + p] = (row[x * 3 + 0] - mean[2]) / stdv[2];
        }
    }
    std::array<int64_t, 4> shape{ 1, 3, rtmH_, rtmW_ };
    auto mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    Ort::Value input = Ort::Value::CreateTensor<float>(mem, bufF_.data(), bufF_.size(), shape.data(), 4);
    const char* inNames[] = { inputName_.c_str() };
    const char* outNames[] = { outputName_.c_str(), outYName_.c_str() };
    auto outputs = session_.Run(Ort::RunOptions{ nullptr }, inNames, &input, 1, outNames, 2);

    // SimCC: her nokta icin x ve y dagilimi; en yuksek deger konumu (2 kat cozunurluk)
    auto sxShape = outputs[0].GetTensorTypeAndShapeInfo().GetShape();
    auto syShape = outputs[1].GetTensorTypeAndShapeInfo().GetShape();
    if (sxShape.size() != 3 || syShape.size() != 3 || sxShape[1] < COCO_COUNT) { hasBox_ = false; return false; }
    const int nx = static_cast<int>(sxShape[2]), ny = static_cast<int>(syShape[2]);
    const float splitX = static_cast<float>(nx) / rtmW_, splitY = static_cast<float>(ny) / rtmH_;
    const float* dx = outputs[0].GetTensorData<float>();
    const float* dy = outputs[1].GetTensorData<float>();
    for (int i = 0; i < COCO_COUNT; ++i) {
        const float* rx = dx + static_cast<size_t>(i) * nx;
        const float* ry = dy + static_cast<size_t>(i) * ny;
        int bx = static_cast<int>(std::max_element(rx, rx + nx) - rx);
        int by = static_cast<int>(std::max_element(ry, ry + ny) - ry);
        out[i].x = box_.x + (bx / splitX) * sx;
        out[i].y = box_.y + (by / splitY) * sy;
        out[i].score = (std::min)(rx[bx], ry[by]);
    }
    boxFromKeypoints(out, bgr.cols, bgr.rows);   // bir sonraki kare icin kutu
    return true;
}

// ---------------- Cok kisilik model ----------------
MultiPoseEstimator::MultiPoseEstimator(const std::filesystem::path& modelPath, bool useGpu) {
    Ort::SessionOptions opts;
    opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
#ifdef USE_DIRECTML
    if (useGpu) {
        try {
            opts.DisableMemPattern();
            opts.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
            Ort::ThrowOnError(OrtSessionOptionsAppendExecutionProvider_DML(opts, 0));
            backend_ = "DirectML (GPU)";
        } catch (const std::exception& e) {
            std::cerr << "DirectML acilamadi (cok kisilik), CPU kullaniliyor: " << e.what() << "\n";
        }
    }
#else
    (void)useGpu;
#endif
    session_ = Ort::Session(env_, modelPath.native().c_str(), opts);
    Ort::AllocatorWithDefaultOptions alloc;
    inputName_ = session_.GetInputNameAllocated(0, alloc).get();
    outputName_ = session_.GetOutputNameAllocated(0, alloc).get();
    inputType_ = session_.GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetElementType();
}

bool MultiPoseEstimator::estimate(const cv::Mat& bgr, std::vector<PersonPose>& out) {
    out.clear();
    if (bgr.empty()) return false;
    // Giris: yukseklik 256, genislik en-boy oranina gore 32'nin kati (16:9 kamerada 448)
    const int H = 256;
    int W = static_cast<int>(std::lround(H * static_cast<double>(bgr.cols) / bgr.rows / 32.0)) * 32;
    W = std::clamp(W, 192, 512);
    cv::Mat rgb, resized;
    cv::cvtColor(bgr, rgb, cv::COLOR_BGR2RGB);
    cv::resize(rgb, resized, cv::Size(W, H), 0, 0, cv::INTER_AREA);

    const size_t n = static_cast<size_t>(W) * H * 3;
    std::array<int64_t, 4> shape{ 1, H, W, 3 };
    auto mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    Ort::Value input{ nullptr };
    switch (inputType_) {
    case ONNX_TENSOR_ELEMENT_DATA_TYPE_INT32:
        bufI_.resize(n);
        for (size_t i = 0; i < n; ++i) bufI_[i] = resized.data[i];
        input = Ort::Value::CreateTensor<int32_t>(mem, bufI_.data(), n, shape.data(), 4);
        break;
    case ONNX_TENSOR_ELEMENT_DATA_TYPE_UINT8:
        bufU8_.assign(resized.data, resized.data + n);
        input = Ort::Value::CreateTensor<uint8_t>(mem, bufU8_.data(), n, shape.data(), 4);
        break;
    case ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT:
        bufF_.resize(n);
        for (size_t i = 0; i < n; ++i) bufF_[i] = static_cast<float>(resized.data[i]);
        input = Ort::Value::CreateTensor<float>(mem, bufF_.data(), n, shape.data(), 4);
        break;
    default:
        throw std::runtime_error("Desteklenmeyen model giris tipi");
    }
    const char* inNames[] = { inputName_.c_str() };
    const char* outNames[] = { outputName_.c_str() };
    auto outputs = session_.Run(Ort::RunOptions{ nullptr }, inNames, &input, 1, outNames, 1);

    // Cikis [1,6,56]: kisi basina 17 x (y, x, skor) + kutu (ymin, xmin, ymax, xmax, skor); 0-1 arasi
    const float* d = outputs[0].GetTensorData<float>();
    size_t count = outputs[0].GetTensorTypeAndShapeInfo().GetElementCount();
    const size_t people = count / 56;
    for (size_t p = 0; p < people; ++p) {
        const float* q = d + p * 56;
        PersonPose pp;
        pp.score = q[55];
        if (pp.score < 0.2f) continue;
        for (int i = 0; i < COCO_COUNT; ++i) {
            pp.kp[i].y = q[i * 3 + 0] * bgr.rows;
            pp.kp[i].x = q[i * 3 + 1] * bgr.cols;
            pp.kp[i].score = q[i * 3 + 2];
        }
        out.push_back(pp);
    }
    std::sort(out.begin(), out.end(), [](const PersonPose& a, const PersonPose& b) { return a.score > b.score; });
    return !out.empty();
}
