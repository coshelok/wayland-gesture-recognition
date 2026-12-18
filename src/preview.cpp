#include <wgr/preview.hpp>
#include <algorithm>
#include <stdexcept>
#include <string>

namespace wgr {

namespace {
void require(bool ok, const char* operation) {
    if (!ok) {
        throw std::runtime_error(std::string(operation) + ": " + SDL_GetError());
    }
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
    for (const auto& hand : hands) {
        const auto point = [&](int point_index) {
            const auto& landmark = hand.landmarks[point_index];
            const float x = mirror ? 1.0f - landmark.x : landmark.x;
            return SDL_FPoint{std::clamp(x, -2.0f, 3.0f) * (width_ - 1),
                              std::clamp(landmark.y, -2.0f, 3.0f) * (height_ - 1)};
        };
        for (const auto& edge : edges) {
            const auto start = point(edge[0]);
            const auto end = point(edge[1]);
            SDL_RenderLine(renderer, start.x, start.y, end.x, end.y);
        }
        for (int point_index = 0; point_index < 21; ++point_index) {
            const auto landmark = point(point_index);
            const SDL_FRect dot{landmark.x - 1.5f, landmark.y - 1.5f, 3.0f, 3.0f};
            SDL_RenderFillRect(renderer, &dot);
        }
    }
    require(SDL_RenderPresent(renderer), "Present preview");
}
} // namespace wgr
