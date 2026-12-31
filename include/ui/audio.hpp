// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <map>
#include <string>
#include <vector>

struct Mix_Chunk;
struct _Mix_Music;

namespace bswm::ui {

// Music plus the phone's own generated sounds, through SDL_mixer.
class Audio {
public:
    enum class Tone { Ring, Alarm, Message, Key };
    Audio();
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    [[nodiscard]] bool available() const noexcept { return open_; }
    void play(Tone tone);
    void loop(Tone tone); // until stop_loop(); music pauses meanwhile
    void stop_loop();

    bool play_music(const std::string& path, std::string& error);
    void pause_music(bool paused);
    void stop_music();
    [[nodiscard]] bool music_playing() const;
    [[nodiscard]] bool music_finished() const;
    [[nodiscard]] double position() const;
    [[nodiscard]] double duration() const;
    void seek(double seconds);
    void set_volume(float v); // 0 to 1

private:
    Mix_Chunk* chunk(Tone tone);
    bool open_{false}, paused_{false}, held_{false};
    int looping_{-1};
    _Mix_Music* music_{nullptr};
    std::map<int, Mix_Chunk*> chunks_;
    std::map<int, std::vector<short>> pcm_;
};

} // namespace bswm::ui
