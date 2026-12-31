// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include "imgui.h"

#include <memory>
#include <string>

struct SDL_Renderer;
struct SDL_Surface;
struct SDL_Texture;

namespace bswm::ui {

// A picture on the GPU.
class Texture {
public:
    Texture(SDL_Texture* t, int w, int h) : t_(t), w(w), h(h) {}
    ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    [[nodiscard]] ImTextureID id() const { return (ImTextureID)(intptr_t)t_; }
    [[nodiscard]] SDL_Texture* raw() const { return t_; }

private:
    SDL_Texture* t_;

public:
    const int w, h;
};

std::shared_ptr<Texture> load_texture(SDL_Renderer* r, const std::string& path, std::string& error);
std::shared_ptr<Texture> texture_from_bytes(SDL_Renderer* r, const std::string& bytes);

} // namespace bswm::ui
