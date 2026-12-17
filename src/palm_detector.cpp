#include <wgr/palm_detector.hpp>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace wgr {
namespace {
constexpr int input_size = 192;
constexpr int anchor_count = 2016;
constexpr float threshold = 0.5f;

// Anchor centers for the two feature map resolutions of the MediaPipe model.
std::vector<cv::Point2f> make_anchors() {
    std::vector<cv::Point2f> anchors;
    anchors.reserve(anchor_count);
    for (const int grid : {24, 12}) {
        const int repeats = grid == 24 ? 2 : 6;
        for (int y = 0; y < grid; ++y)
            for (int x = 0; x < grid; ++x)
                for (int k = 0; k < repeats; ++k)
                    anchors.emplace_back((x + 0.5f) / grid, (y + 0.5f) / grid);
    }
    return anchors;
}
}

PalmDetector::PalmDetector(const std::string& model_path)
    : net_(cv::dnn::readNetFromONNX(model_path)), anchors_(make_anchors()) {
    if (net_.empty()) throw std::runtime_error("Could not load palm model");
    net_.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
    net_.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
}

std::vector<Palm> PalmDetector::detect(const cv::Mat& frame) {
    if (frame.empty() || frame.type() != CV_8UC3)
        throw std::invalid_argument("Palm detector requires a BGR frame");

    const float ratio = static_cast<float>(input_size) / std::max(frame.cols, frame.rows);
    const int width = std::clamp(cvRound(frame.cols * ratio), 1, input_size);
    const int height = std::clamp(cvRound(frame.rows * ratio), 1, input_size);
    const int left = (input_size - width) / 2;
    const int top = (input_size - height) / 2;
    cv::Mat resized, padded, rgb;
    cv::resize(frame, resized, {width, height});
    cv::copyMakeBorder(resized, padded, top, input_size - height - top,
                       left, input_size - width - left, cv::BORDER_CONSTANT);
    cv::cvtColor(padded, rgb, cv::COLOR_BGR2RGB);
    rgb.convertTo(rgb, CV_32F, 1.0 / 255.0);
    // The exported model expects NHWC, not the usual NCHW blob.
    const int shape[] = {1, input_size, input_size, 3};
    cv::Mat input(4, shape, CV_32F, rgb.data);
    net_.setInput(input);

    std::vector<cv::Mat> outputs;
    net_.forward(outputs, net_.getUnconnectedOutLayersNames());
    cv::Mat regression, logits;
    for (const auto& output : outputs) {
        if (output.type() != CV_32F) continue;
        if (output.total() == anchor_count * 18)
            regression = output.clone().reshape(1, anchor_count);
        else if (output.total() == anchor_count)
            logits = output.clone().reshape(1, anchor_count);
    }
    if (regression.empty() || logits.empty())
        throw std::runtime_error("Unexpected palm model outputs (expected 2016 x 18 and 2016 x 1)");

    const float sx = static_cast<float>(frame.cols) / width;
    const float sy = static_cast<float>(frame.rows) / height;
    std::vector<Palm> candidates;
    std::vector<cv::Rect2d> boxes;
    std::vector<float> scores;
    for (int i = 0; i < anchor_count; ++i) {
        const float logit = logits.at<float>(i, 0);
        if (!std::isfinite(logit)) continue;
        const float score = 1.0f / (1.0f + std::exp(-std::clamp(logit, -100.f, 100.f)));
        if (score < threshold) continue;
        const float* d = regression.ptr<float>(i);
        if (!std::all_of(d, d + 18, [](float v) { return std::isfinite(v); })
            || d[2] <= 0 || d[3] <= 0) continue;

        const auto anchor = anchors_[i] * static_cast<float>(input_size);
        const auto project = [&](float x, float y) {
            return cv::Point2f((x + anchor.x - left) * sx, (y + anchor.y - top) * sy);
        };
        Palm palm{};
        const auto corner = project(d[0] - d[2] / 2, d[1] - d[3] / 2);
        palm.box = {corner.x, corner.y, d[2] * sx, d[3] * sy};
        for (int j = 0; j < 7; ++j)
            palm.landmarks[j] = project(d[4 + j * 2], d[5 + j * 2]);
        palm.confidence = score;
        candidates.push_back(palm);
        boxes.emplace_back(palm.box.x, palm.box.y, palm.box.width, palm.box.height);
        scores.push_back(score);
    }
    std::vector<int> kept;
    cv::dnn::NMSBoxes(boxes, scores, threshold, 0.3f, kept);
    std::vector<Palm> result;
    for (const int i : kept) result.push_back(candidates[i]);
    return result;
}
}
