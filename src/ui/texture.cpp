// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "ui/texture.hpp"

#include <SDL.h>
#include <SDL_image.h>

#include <algorithm>

namespace bswm::ui {

Texture::~Texture() { SDL_DestroyTexture(t_); }

static std::shared_ptr<Texture> upload(SDL_Renderer* r, SDL_Surface* s) {
    if (!s) return nullptr;
    // Photos can be larger than the GPU allows.
    SDL_RendererInfo info{};
    SDL_GetRendererInfo(r, &info);
    int limit = info.max_texture_width > 0 ? std::min({info.max_texture_width, info.max_texture_height, 4096}) : 4096;
    int big = std::max(s->w, s->h);
    if (big > limit) {
        SDL_Surface* small = SDL_CreateRGBSurfaceWithFormat(0, std::max(1, s->w * limit / big), std::max(1, s->h * limit / big), 32, SDL_PIXELFORMAT_RGBA32);
        SDL_Surface* rgba = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0);
        if (small && rgba) SDL_BlitScaled(rgba, nullptr, small, nullptr);
        SDL_FreeSurface(rgba);
        SDL_FreeSurface(s);
        if (!(s = small)) return nullptr;
    }
    SDL_Texture* t = SDL_CreateTextureFromSurface(r, s);
    int w = s->w, h = s->h;
    SDL_FreeSurface(s);
    if (!t) return nullptr;
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    return std::make_shared<Texture>(t, w, h);
}

std::shared_ptr<Texture> load_texture(SDL_Renderer* r, const std::string& path, std::string& error) {
    auto t = upload(r, IMG_Load(path.c_str()));
    if (!t) error = SDL_GetError();
    return t;
}

std::shared_ptr<Texture> texture_from_bytes(SDL_Renderer* r, const std::string& b) {
    return b.empty() ? nullptr : upload(r, IMG_Load_RW(SDL_RWFromConstMem(b.data(), (int)b.size()), 1));
}

} // namespace bswm::ui
