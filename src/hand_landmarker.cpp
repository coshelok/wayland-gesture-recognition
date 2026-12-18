#include <wgr/hand_landmarker.hpp>
#include <mediapipe/tasks/c/vision/hand_landmarker/hand_landmarker.h>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <utility>

namespace wgr {

namespace {
void check(MpStatus status, char* error, const char* operation) {
    std::unique_ptr<char, decltype(&MpErrorFree)> message(error, &MpErrorFree);
    if (status != kMpOk) {
        throw std::runtime_error(std::string(operation) + ": " +
                                 (message ? message.get() : std::to_string(static_cast<int>(status))));
    }
}

struct ImageGuard {
    MpImagePtr image = nullptr;

    ~ImageGuard() {
        if (image) {
            MpImageFree(image);
        }
    }
};

struct ResultGuard {
    HandLandmarkerResult value{};
    bool valid = false;

    ~ResultGuard() {
        if (valid) {
            MpHandLandmarkerCloseResult(&value);
        }
    }
};

void create_image(const RgbFrame& frame, std::vector<std::uint8_t>& packed, ImageGuard& image) {
    if (!frame.pixels || frame.width <= 0 || frame.height <= 0 || frame.pitch <= 0) {
        throw std::invalid_argument("Expected non-empty RGB24 image");
    }

    const auto row_bytes = static_cast<std::size_t>(frame.width) * 3;
    if (row_bytes > static_cast<std::size_t>(frame.pitch) ||
        row_bytes > static_cast<std::size_t>(std::numeric_limits<int>::max()) / frame.height) {
        throw std::invalid_argument("Invalid RGB24 dimensions or pitch");
    }
    const auto bytes = row_bytes * frame.height;
    const auto* pixels = frame.pixels;
    // MediaPipe expects consecutive rows. Copy only when SDL adds padding between rows.
    if (row_bytes != static_cast<std::size_t>(frame.pitch)) {
        packed.resize(bytes);
        for (int y = 0; y < frame.height; ++y) {
            const auto* row = frame.pixels + static_cast<std::size_t>(y) * frame.pitch;
            std::memcpy(packed.data() + y * row_bytes, row, row_bytes);
        }
        pixels = packed.data();
    }

    char* error = nullptr;
    const auto status =
        MpImageCreateFromUint8Data(kMpImageFormatSrgb, frame.width, frame.height, pixels,
                                   static_cast<int>(bytes), &image.image, &error);
    check(status, error, "Create MediaPipe image");
}

// MediaPipe uses different types for image and world landmarks.
// Both provide the same 21 points and need the same coordinate checks.
bool copy_landmarks(const auto& source, std::array<Point3, 21>& points) {
    if (!source.landmarks || source.landmarks_count != points.size()) {
        return false;
    }

    bool valid = true;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto& point = source.landmarks[i];
        points[i] = {point.x, point.y, point.z};
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) {
            valid = false;
        }
    }
    return valid;
}

void copy_handedness(const Categories& labels, Hand& hand) {
    if (!labels.categories || labels.categories_count == 0) {
        return;
    }
    const auto& label = labels.categories[0];
    if (label.category_name) {
        hand.handedness = label.category_name;
    }
    hand.handedness_score = label.score;
}

std::vector<Hand> read_hands(const HandLandmarkerResult& result) {
    std::vector<Hand> hands;
    hands.reserve(result.hand_landmarks_count);
    for (std::uint32_t i = 0; i < result.hand_landmarks_count; ++i) {
        Hand hand{};
        if (!copy_landmarks(result.hand_landmarks[i], hand.landmarks)) {
            continue;
        }

        // If world coordinates are missing or invalid, pose recognition uses image landmarks.
        if (i < result.hand_world_landmarks_count) {
            hand.has_world_landmarks =
                copy_landmarks(result.hand_world_landmarks[i], hand.world_landmarks);
        }
        if (i < result.handedness_count) {
            copy_handedness(result.handedness[i], hand);
        }
        hands.push_back(std::move(hand));
    }
    return hands;
}
} // namespace

struct HandLandmarker::Impl {
    MpHandLandmarkerPtr handle = nullptr;
    std::vector<std::uint8_t> packed;

    ~Impl() {
        if (handle) {
            char* error = nullptr;
            MpHandLandmarkerClose(handle, &error);
            if (error) {
                MpErrorFree(error);
            }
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

std::vector<Hand> HandLandmarker::detect(const RgbFrame& frame, std::int64_t timestamp_ms) {
    ImageGuard image;
    create_image(frame, impl_->packed, image);

    ResultGuard result;
    char* error = nullptr;
    const auto status = MpHandLandmarkerDetectForVideo(impl_->handle, image.image, nullptr,
                                                       timestamp_ms, &result.value, &error);
    result.valid = status == kMpOk;
    check(status, error, "Detect hand landmarks");

    // Copy the data before ResultGuard releases MediaPipe's memory.
    return read_hands(result.value);
}
} // namespace wgr
