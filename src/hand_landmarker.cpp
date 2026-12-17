#include <wgr/hand_landmarker.hpp>
#include <mediapipe/tasks/c/vision/hand_landmarker/hand_landmarker.h>
#include <opencv2/imgproc.hpp>

#include <cmath>
#include <limits>
#include <stdexcept>

namespace wgr {
namespace {
void check(MpStatus status, char* error, const char* operation) {
    std::unique_ptr<char, decltype(&MpErrorFree)> message(error, &MpErrorFree);
    if (status != kMpOk)
        throw std::runtime_error(std::string(operation) + ": " +
            (message ? message.get() : std::to_string(static_cast<int>(status))));
}

struct ImageGuard {
    MpImagePtr image = nullptr;
    ~ImageGuard() { if (image) MpImageFree(image); }
};
struct ResultGuard {
    HandLandmarkerResult value{};
    bool valid = false;
    ~ResultGuard() { if (valid) MpHandLandmarkerCloseResult(&value); }
};
}

struct HandLandmarker::Impl {
    MpHandLandmarkerPtr handle = nullptr;
    cv::Mat rgb;
    ~Impl() {
        if (handle) {
            char* error = nullptr;
            MpHandLandmarkerClose(handle, &error);
            if (error) MpErrorFree(error);
        }
    }
};

HandLandmarker::HandLandmarker(const std::string& model, int max_hands)
    : impl_(std::make_unique<Impl>()) {
    HandLandmarkerOptions options{};
    options.base_options.model_asset_path = model.c_str();
    options.base_options.delegate = CPU;
    options.running_mode = VIDEO;
    options.num_hands = max_hands;
    options.min_hand_detection_confidence = 0.5f;
    options.min_hand_presence_confidence = 0.5f;
    options.min_tracking_confidence = 0.5f;
    char* error = nullptr;
    const auto status = MpHandLandmarkerCreate(&options, &impl_->handle, &error);
    check(status, error, "Create Hand Landmarker");
}

HandLandmarker::~HandLandmarker() = default;

std::vector<Hand> HandLandmarker::detect(const cv::Mat& frame, std::int64_t timestamp_ms) {
    if (frame.empty() || frame.type() != CV_8UC3)
        throw std::invalid_argument("Expected non-empty BGR8 image");
    cv::cvtColor(frame, impl_->rgb, cv::COLOR_BGR2RGB);
    if (!impl_->rgb.isContinuous()) impl_->rgb = impl_->rgb.clone();
    const auto bytes = impl_->rgb.total() * impl_->rgb.elemSize();
    if (bytes > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw std::invalid_argument("Image too large");

    ImageGuard image;
    char* error = nullptr;
    auto status = MpImageCreateFromUint8Data(kMpImageFormatSrgb,
        impl_->rgb.cols, impl_->rgb.rows, impl_->rgb.data,
        static_cast<int>(bytes), &image.image, &error);
    check(status, error, "Create MediaPipe image");

    ResultGuard result;
    error = nullptr;
    status = MpHandLandmarkerDetectForVideo(impl_->handle, image.image,
        nullptr, timestamp_ms, &result.value, &error);
    result.valid = status == kMpOk;
    check(status, error, "Detect hand landmarks");

    const auto& value = result.value;
    std::vector<Hand> hands;
    hands.reserve(value.hand_landmarks_count);
    for (std::uint32_t i = 0; i < value.hand_landmarks_count; ++i) {
        const auto& list = value.hand_landmarks[i];
        if (list.landmarks_count != 21 || !list.landmarks) continue;
        Hand hand{};
        bool finite = true;
        for (int j = 0; j < 21; ++j) {
            const auto& p = list.landmarks[j];
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) {
                finite = false;
                break;
            }
            hand.landmarks[j] = {p.x, p.y, p.z};
        }
        if (!finite) continue;
        if (i < value.hand_world_landmarks_count) {
            const auto& world = value.hand_world_landmarks[i];
            if (world.landmarks_count == 21 && world.landmarks) {
                hand.has_world_landmarks = true;
                for (int j = 0; j < 21; ++j) {
                    const auto& p = world.landmarks[j];
                    hand.world_landmarks[j] = {p.x, p.y, p.z};
                    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
                        hand.has_world_landmarks = false;
                }
            }
        }
        if (i < value.handedness_count) {
            const auto& categories = value.handedness[i];
            if (categories.categories_count && categories.categories) {
                const auto& category = categories.categories[0];
                if (category.category_name) hand.handedness = category.category_name;
                hand.handedness_score = category.score;
            }
        }
        hands.push_back(std::move(hand));
    }
    return hands;
}
}
