#include <wgr/hand_pose.hpp>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace wgr {
namespace {
constexpr int size = 224;
constexpr float confidence_threshold = 0.8f;

// Map the palm to an upright square crop with room for extended fingers.
// The inverse affine map returns predictions to original image coordinates.
cv::Point2f transform(const cv::Mat& m, cv::Point2f p) {
    return {static_cast<float>(m.at<double>(0,0)*p.x + m.at<double>(0,1)*p.y + m.at<double>(0,2)),
            static_cast<float>(m.at<double>(1,0)*p.x + m.at<double>(1,1)*p.y + m.at<double>(1,2))};
}
}

HandPoseEstimator::HandPoseEstimator(const std::string& path)
    : net_(cv::dnn::readNetFromONNX(path)) {
    if (net_.empty()) throw std::runtime_error("Could not load hand pose model");
    net_.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
    net_.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
}

std::optional<HandPose> HandPoseEstimator::estimate(const cv::Mat& frame, const Palm& palm) {
    const auto direction = palm.landmarks[2] - palm.landmarks[0];
    if (cv::norm(direction) < 1.0) return std::nullopt;
    const auto center = (palm.landmarks[0] + palm.landmarks[2]) * 0.5f;
    const double angle = 90.0 + std::atan2(direction.y, direction.x) * 180.0 / CV_PI;
    const double radians = angle * CV_PI / 180.0;
    const double a = std::cos(radians);
    const double b = std::sin(radians);
    cv::Mat affine(2, 3, CV_64F);
    affine.at<double>(0, 0) = a;
    affine.at<double>(0, 1) = b;
    affine.at<double>(0, 2) = (1.0 - a) * center.x - b * center.y;
    affine.at<double>(1, 0) = -b;
    affine.at<double>(1, 1) = a;
    affine.at<double>(1, 2) = b * center.x + (1.0 - a) * center.y;

    float xmin = std::numeric_limits<float>::max(), ymin = xmin;
    float xmax = -xmin, ymax = -xmin;
    for (const auto& p : palm.landmarks) {
        const auto q = transform(affine, p);
        xmin = std::min(xmin, q.x); xmax = std::max(xmax, q.x);
        ymin = std::min(ymin, q.y); ymax = std::max(ymax, q.y);
    }
    const float h = ymax - ymin;
    const float side = 3.0f * std::max(xmax - xmin, h);
    if (!std::isfinite(side) || side < 2.0f) return std::nullopt;
    const double scale = size / static_cast<double>(side);
    const double cx = (xmin + xmax) / 2.0;
    const double cy = (ymin + ymax) / 2.0 - 0.4 * h;
    affine.at<double>(0,2) -= cx - side / 2.0;
    affine.at<double>(1,2) -= cy - side / 2.0;
    for (int row = 0; row < 2; ++row)
        for (int col = 0; col < 3; ++col)
            affine.at<double>(row, col) *= scale;

    cv::Mat crop, rgb;
    cv::warpAffine(frame, crop, affine, {size,size}, cv::INTER_LINEAR, cv::BORDER_CONSTANT);
    cv::cvtColor(crop, rgb, cv::COLOR_BGR2RGB);
    rgb.convertTo(rgb, CV_32F, 1.0 / 255.0);
    const int shape[] = {1,size,size,3};
    cv::Mat input(4, shape, CV_32F, rgb.data);
    net_.setInput(input);

    // Explicit output names avoid confusing screen and world landmarks.
    std::vector<cv::Mat> outputs;
    const std::vector<cv::String> names = {"Identity", "Identity_1"};
    net_.forward(outputs, names);
    if (outputs.size() != 2 || outputs[0].total() != 63 || outputs[1].total() != 1
        || outputs[0].type() != CV_32F || outputs[1].type() != CV_32F)
        throw std::runtime_error("Unexpected hand pose model outputs");
    const float confidence = outputs[1].ptr<float>()[0];
    if (!std::isfinite(confidence) || confidence < confidence_threshold) return std::nullopt;

    const double m00 = affine.at<double>(0,0), m01 = affine.at<double>(0,1);
    const double m10 = affine.at<double>(1,0), m11 = affine.at<double>(1,1);
    const double tx = affine.at<double>(0,2), ty = affine.at<double>(1,2);
    const double det = m00*m11 - m01*m10;
    if (!std::isfinite(det) || std::abs(det) < 1e-12) return std::nullopt;
    const double i00 = m11/det, i01 = -m01/det;
    const double i10 = -m10/det, i11 = m00/det;
    cv::Mat inverse(2, 3, CV_64F);
    inverse.at<double>(0, 0) = i00;
    inverse.at<double>(0, 1) = i01;
    inverse.at<double>(0, 2) = -(i00*tx + i01*ty);
    inverse.at<double>(1, 0) = i10;
    inverse.at<double>(1, 1) = i11;
    inverse.at<double>(1, 2) = -(i10*tx + i11*ty);
    const cv::Mat values = outputs[0].clone();
    const float* raw = values.ptr<float>();
    HandPose hand{};
    hand.confidence = confidence;
    for (int i = 0; i < 21; ++i) {
        if (!std::isfinite(raw[3*i]) || !std::isfinite(raw[3*i+1]) || !std::isfinite(raw[3*i+2]))
            return std::nullopt;
        const auto p = transform(inverse, {raw[3*i],raw[3*i+1]});
        hand.landmarks[i] = {p.x,p.y,static_cast<float>(raw[3*i+2]/scale)};
    }
    return hand;
}

void draw_hand(cv::Mat& frame, const HandPose& hand) {
    constexpr int edges[][2] = {
        {0,1},{1,2},{2,3},{3,4},{0,5},{5,6},{6,7},{7,8},
        {5,9},{9,10},{10,11},{11,12},{9,13},{13,14},{14,15},{15,16},
        {13,17},{17,18},{18,19},{19,20},{0,17}
    };
    const auto point = [&](int i) {
        return cv::Point(cvRound(hand.landmarks[i].x),cvRound(hand.landmarks[i].y));
    };
    for (const auto& edge : edges)
        cv::line(frame, point(edge[0]),point(edge[1]),{0,220,0},2,cv::LINE_AA);
    for (int i=0;i<21;++i)
        cv::circle(frame,point(i),3,{0,255,255},-1,cv::LINE_AA);
    cv::putText(frame,std::to_string(cvRound(hand.confidence*100))+"%",
                point(0),cv::FONT_HERSHEY_SIMPLEX,0.5,{0,220,0},1);
}
}
