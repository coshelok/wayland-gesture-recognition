#include <wgr/preview.hpp>
#include <algorithm>
#include <array>
#include <cstddef>
#include <stdexcept>
#include <string>

namespace wgr {

namespace {
void require(bool ok, const char* operation) {
    if (!ok) {
        throw std::runtime_error(std::string(operation) + ": " + SDL_GetError());
    }
}

SDL_FPoint preview_point(const Point3& landmark, int width, int height, bool mirror) {
    float x = landmark.x;
    if (mirror) {
        x = 1.0f - x;
    }

    // Keep off-screen points outside the frame so fingers can cross the image edge.
    // Limit extreme coordinates before passing them to SDL.
    SDL_FPoint point;
    point.x = std::clamp(x, -2.0f, 3.0f) * (width - 1);
    point.y = std::clamp(landmark.y, -2.0f, 3.0f) * (height - 1);
    return point;
}
} // namespace

Preview::Preview(int width, int height) : width_(width), height_(height) {
    window_.reset(SDL_CreateWindow("WGR", width, height, SDL_WINDOW_RESIZABLE));
    require(bool(window_), "Create preview window");
    // A small diagnostic window does not need to wake a discrete GPU.
    renderer_.reset(SDL_CreateRenderer(window_.get(), "software"));
    require(bool(renderer_), "Create software renderer");
    texture_.reset(SDL_CreateTexture(renderer_.get(), SDL_PIXELFORMAT_RGB24,
                                     SDL_TEXTUREACCESS_STREAMING, width, height));
    require(bool(texture_), "Create camera texture");
    require(SDL_SetRenderLogicalPresentation(renderer_.get(), width, height,
                                             SDL_LOGICAL_PRESENTATION_LETTERBOX),
            "Set preview dimensions");
}

void Preview::draw(const RgbFrame& frame, const std::vector<Hand>& hands, bool mirror) {
    if (frame.width != width_ || frame.height != height_) {
        throw std::runtime_error("Camera dimensions changed during capture");
    }
    auto* renderer = renderer_.get();
    require(SDL_UpdateTexture(texture_.get(), nullptr, frame.pixels, frame.pitch),
            "Update camera texture");
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    require(SDL_RenderClear(renderer), "Clear preview");
    require(SDL_RenderTextureRotated(renderer, texture_.get(), nullptr, nullptr, 0, nullptr,
                                     mirror ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE),
            "Draw preview");

    constexpr int edges[][2] = {{0, 1},   {1, 2},   {2, 3},   {3, 4},   {0, 5},   {5, 6},   {6, 7},
                                {7, 8},   {5, 9},   {9, 10},  {10, 11}, {11, 12}, {9, 13},  {13, 14},
                                {14, 15}, {15, 16}, {13, 17}, {17, 18}, {18, 19}, {19, 20}, {0, 17}};
    SDL_SetRenderDrawColor(renderer, 0, 235, 105, 255);
    for (const Hand& hand : hands) {
        // Lines and dots share the same 21 pixel positions.
        std::array<SDL_FPoint, 21> points;
        for (std::size_t i = 0; i < points.size(); ++i) {
            points[i] = preview_point(hand.landmarks[i], width_, height_, mirror);
        }

        for (const auto& edge : edges) {
            const SDL_FPoint start = points[edge[0]];
            const SDL_FPoint end = points[edge[1]];
            SDL_RenderLine(renderer, start.x, start.y, end.x, end.y);
        }
        for (const SDL_FPoint& point : points) {
            const SDL_FRect dot{point.x - 1.5f, point.y - 1.5f, 3.0f, 3.0f};
            SDL_RenderFillRect(renderer, &dot);
        }
    }
    require(SDL_RenderPresent(renderer), "Present preview");
}
} // namespace wgr
