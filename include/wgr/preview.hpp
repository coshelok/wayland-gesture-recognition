#pragma once

#include <wgr/frame.hpp>
#include <wgr/hand_landmarker.hpp>
#include <SDL3/SDL.h>
#include <memory>
#include <vector>

namespace wgr {

class Preview {
public:
    Preview(int width, int height);
    void draw(const RgbFrame& frame, const std::vector<Hand>& hands, bool mirror);

private:
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window_{nullptr, &SDL_DestroyWindow};
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer_{nullptr,
                                                                            &SDL_DestroyRenderer};
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture_{nullptr, &SDL_DestroyTexture};
    int width_, height_;
};
} // namespace wgr
