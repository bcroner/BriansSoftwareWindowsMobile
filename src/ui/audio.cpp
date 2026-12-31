// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "ui/audio.hpp"

#include <SDL.h>
#include <SDL_mixer.h>

#include <algorithm>
#include <cmath>

namespace bswm::ui {

namespace { constexpr int kRate = 44100, kLoopChannel = 0; }

Audio::Audio() {
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return;
    Mix_Init(MIX_INIT_MP3 | MIX_INIT_OGG | MIX_INIT_FLAC);
    open_ = Mix_OpenAudio(kRate, AUDIO_S16SYS, 2, 2048) == 0;
    if (open_) { Mix_AllocateChannels(8); Mix_ReserveChannels(1); }
}

Audio::~Audio() {
    if (open_) {
        Mix_HaltChannel(-1);
        stop_music();
        for (auto& c : chunks_) Mix_FreeChunk(c.second);
        Mix_CloseAudio();
    }
    Mix_Quit();
}

Mix_Chunk* Audio::chunk(Tone tone) {
    auto it = chunks_.find((int)tone);
    if (it != chunks_.end()) return it->second;
    struct Note { double start, length, hz; };
    std::vector<Note> notes;
    double total = 0.06;
    switch (tone) {
        case Tone::Ring: notes = {{0, .18, 784}, {.2, .18, 988}, {.4, .3, 1175}, {.9, .18, 784}, {1.1, .18, 988}, {1.3, .3, 1175}}; total = 3; break;
        case Tone::Alarm: notes = {{0, .12, 1047}, {.2, .12, 1047}, {.4, .12, 1047}, {.6, .12, 1319}}; total = 1.2; break;
        case Tone::Message: notes = {{0, .12, 880}, {.13, .25, 1319}}; total = .5; break;
        case Tone::Key: notes = {{0, .05, 660}}; break;
    }
    auto& pcm = pcm_[(int)tone];
    pcm.assign((size_t)(total * kRate) * 2, 0);
    double loud = tone == Tone::Key ? 0.08 : 0.3;
    for (const auto& n : notes) {
        int count = (int)(n.length * kRate), first = (int)(n.start * kRate);
        for (int i = 0; i < count; ++i) {
            double t = (double)i / kRate, env = std::min({1.0, t / 0.005, (n.length - t) / 0.03});
            double v = (std::sin(2 * M_PI * n.hz * t) + 0.3 * std::sin(4 * M_PI * n.hz * t)) * env * loud;
            size_t at = (size_t)(first + i) * 2;
            if (at + 1 < pcm.size()) pcm[at] = pcm[at + 1] = (short)(std::clamp(v, -1.0, 1.0) * 32000);
        }
    }
    // The device may have opened with another format, so convert through SDL.
    int freq = 0, ch = 0;
    Uint16 fmt = 0;
    Mix_QuerySpec(&freq, &fmt, &ch);
    SDL_AudioCVT cvt;
    int need = SDL_BuildAudioCVT(&cvt, AUDIO_S16SYS, 2, kRate, fmt, (Uint8)ch, freq);
    Mix_Chunk* c = nullptr;
    if (need > 0) {
        cvt.len = (int)(pcm.size() * 2);
        std::vector<Uint8> buf((size_t)(cvt.len * cvt.len_mult));
        std::copy_n((const Uint8*)pcm.data(), cvt.len, buf.begin());
        cvt.buf = buf.data();
        SDL_ConvertAudio(&cvt);
        pcm.assign((size_t)(cvt.len_cvt + 1) / 2, 0);
        std::copy_n(buf.begin(), cvt.len_cvt, (Uint8*)pcm.data());
        c = Mix_QuickLoad_RAW((Uint8*)pcm.data(), (Uint32)cvt.len_cvt);
    } else if (need == 0) c = Mix_QuickLoad_RAW((Uint8*)pcm.data(), (Uint32)(pcm.size() * 2));
    chunks_[(int)tone] = c;
    return c;
}

void Audio::play(Tone t) { if (open_) if (auto* c = chunk(t)) Mix_PlayChannel(-1, c, 0); }

void Audio::loop(Tone t) {
    if (!open_ || looping_ == (int)t) return;
    if (auto* c = chunk(t)) Mix_PlayChannel(kLoopChannel, c, -1);
    looping_ = (int)t;
    if (music_playing()) { Mix_PauseMusic(); held_ = true; }
}

void Audio::stop_loop() {
    if (!open_ || looping_ < 0) return;
    Mix_HaltChannel(kLoopChannel);
    looping_ = -1;
    if (held_ && !paused_) Mix_ResumeMusic();
    held_ = false;
}

bool Audio::play_music(const std::string& path, std::string& error) {
    if (!open_) { error = "No sound device"; return false; }
    stop_music();
    music_ = Mix_LoadMUS(path.c_str());
    if (!music_ || Mix_PlayMusic(music_, 1) != 0) { error = Mix_GetError(); stop_music(); return false; }
    paused_ = false;
    return true;
}
void Audio::pause_music(bool p) { if (!open_ || !music_) return; paused_ = p; if (p) Mix_PauseMusic(); else Mix_ResumeMusic(); }
void Audio::stop_music() { if (music_) { Mix_HaltMusic(); Mix_FreeMusic(music_); } music_ = nullptr; paused_ = false; }
bool Audio::music_playing() const { return music_ && Mix_PlayingMusic() && !Mix_PausedMusic(); }
bool Audio::music_finished() const { return music_ && !Mix_PlayingMusic(); }
double Audio::position() const {
#if SDL_MIXER_VERSION_ATLEAST(2, 6, 0)
    return music_ ? std::max(0.0, Mix_GetMusicPosition(music_)) : 0;
#else
    return 0;
#endif
}
double Audio::duration() const {
#if SDL_MIXER_VERSION_ATLEAST(2, 6, 0)
    return music_ ? std::max(0.0, Mix_MusicDuration(music_)) : 0;
#else
    return 0;
#endif
}
void Audio::seek(double s) { if (music_) Mix_SetMusicPosition(s); }
void Audio::set_volume(float v) { if (open_) Mix_VolumeMusic((int)(std::clamp(v, 0.0f, 1.0f) * MIX_MAX_VOLUME)); }

} // namespace bswm::ui
