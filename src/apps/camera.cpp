// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/app.hpp"
#include "core/storage.hpp"
#include "ui/texture.hpp"
#include "ui/widgets.hpp"

#include <SDL.h>
#include <SDL_image.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <ctime>
#include <vector>

#if defined(__linux__)
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace bswm::apps {

namespace {

// A camera that offers plain YUYV frames through Video4Linux, as USB cameras do.
class Capture {
public:
    ~Capture() { close(); }
    bool open(int index, std::string& error);
    void close();
    bool frame(std::vector<Uint8>& yuyv);
    int w{0}, h{0}, pitch{0};

private:
#if defined(__linux__)
    static int ctl(int fd, unsigned long r, void* a) { int e; do e = ::ioctl(fd, r, a); while (e < 0 && errno == EINTR); return e; }
    int fd_{-1};
#endif
    struct Map { void* p; size_t n; };
    std::vector<Map> maps_;
};

#if defined(__linux__)
bool Capture::open(int index, std::string& error) {
    close();
    fd_ = ::open(("/dev/video" + std::to_string(index)).c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd_ < 0) { error = errno == ENOENT ? "No camera found." : std::string("Could not open the camera: ") + std::strerror(errno); return false; }
    v4l2_capability cap{};
    v4l2_format f{};
    f.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    f.fmt.pix.width = 1280;
    f.fmt.pix.height = 720;
    f.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
    f.fmt.pix.field = V4L2_FIELD_ANY;
    v4l2_requestbuffers req{};
    req.count = 4;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;
    bool ok = ctl(fd_, VIDIOC_QUERYCAP, &cap) == 0 && (cap.device_caps & V4L2_CAP_VIDEO_CAPTURE) && (cap.device_caps & V4L2_CAP_STREAMING) &&
              ctl(fd_, VIDIOC_S_FMT, &f) == 0 && f.fmt.pix.pixelformat == V4L2_PIX_FMT_YUYV && ctl(fd_, VIDIOC_REQBUFS, &req) == 0 && req.count >= 2;
    if (!ok) { error = "This camera uses a format the app cannot read yet."; close(); return false; }
    for (unsigned i = 0; i < req.count; ++i) {
        v4l2_buffer b{};
        b.type = req.type;
        b.memory = req.memory;
        b.index = i;
        void* p = ctl(fd_, VIDIOC_QUERYBUF, &b) == 0 ? ::mmap(nullptr, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, b.m.offset) : MAP_FAILED;
        if (p == MAP_FAILED) { error = "The camera ran out of memory."; close(); return false; }
        maps_.push_back({p, b.length});
        ctl(fd_, VIDIOC_QBUF, &b);
    }
    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ctl(fd_, VIDIOC_STREAMON, &type) != 0) { error = std::string("The camera would not start: ") + std::strerror(errno); close(); return false; }
    w = (int)f.fmt.pix.width;
    h = (int)f.fmt.pix.height;
    pitch = std::max((int)f.fmt.pix.bytesperline, w * 2);
    return true;
}
void Capture::close() {
    for (auto& m : maps_) ::munmap(m.p, m.n);
    maps_.clear();
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
}
bool Capture::frame(std::vector<Uint8>& out) {
    if (fd_ < 0) return false;
    bool got = false;
    v4l2_buffer b{};
    b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    b.memory = V4L2_MEMORY_MMAP;
    // Take the newest frame and hand older ones straight back.
    while (ctl(fd_, VIDIOC_DQBUF, &b) == 0) {
        if (b.index < maps_.size() && maps_[b.index].n >= (size_t)pitch * (size_t)h) {
            auto* p = static_cast<const Uint8*>(maps_[b.index].p);
            out.assign(p, p + (size_t)pitch * (size_t)h);
            got = true;
        }
        ctl(fd_, VIDIOC_QBUF, &b);
    }
    return got;
}
#else
bool Capture::open(int, std::string& error) { error = "The camera works on Linux only."; return false; }
void Capture::close() {}
bool Capture::frame(std::vector<Uint8>&) { return false; }
#endif

class Camera final : public App {
public:
    explicit Camera(AppContext& c) : App(c) {}
    const char* title() const override { return "Camera"; }
    void hidden() override { cap_.close(); on_ = tried_ = false; tex_.reset(); }

    void render() override {
        if (!tried_) start();
        if (!on_) {
            ui::error_text(error_);
            if (ImGui::Button("Try again")) start();
            if (ImGui::Button("Next camera")) { index_ = (index_ + 1) % 8; start(); }
        } else {
            if (cap_.frame(frame_) && tex_) SDL_UpdateTexture(tex_->raw(), nullptr, frame_.data(), cap_.pitch);
            ImVec2 a = ImGui::GetContentRegionAvail();
            a.y -= 72;
            if (tex_) { float s = std::min(a.x / (float)tex_->w, a.y / (float)tex_->h); ImGui::Image(tex_->id(), {(float)tex_->w * s, (float)tex_->h * s}); }
            ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 72);
            ImGui::BeginDisabled(frame_.empty());
            if (ui::primary_button("Take photo", {ImGui::GetContentRegionAvail().x - 98, 56})) shoot();
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Photos", {90, 56})) ctx.open("bswm-files", core::pictures_dir().string());
        }
    }

private:
    void start() {
        tried_ = true;
        error_.clear();
        frame_.clear();
        on_ = cap_.open(index_, error_);
        if (!on_) return;
        SDL_Texture* t = SDL_CreateTexture(ctx.renderer, SDL_PIXELFORMAT_YUY2, SDL_TEXTUREACCESS_STREAMING, cap_.w, cap_.h);
        tex_ = t ? std::make_shared<ui::Texture>(t, cap_.w, cap_.h) : nullptr;
    }
    void shoot() {
        SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, cap_.w, cap_.h, 24, SDL_PIXELFORMAT_RGB24);
        bool ok = s && SDL_ConvertPixels(cap_.w, cap_.h, SDL_PIXELFORMAT_YUY2, frame_.data(), cap_.pitch, SDL_PIXELFORMAT_RGB24, s->pixels, s->pitch) == 0;
        std::time_t now = std::time(nullptr);
        std::tm t{};
        localtime_r(&now, &t);
        char name[48];
        std::strftime(name, sizeof name, "Photo %Y-%m-%d %H.%M.%S.jpg", &t);
        std::error_code ec;
        std::filesystem::create_directories(core::pictures_dir(), ec);
        auto path = core::unused_path(core::pictures_dir() / name);
        ok = ok && IMG_SaveJPG(s, path.c_str(), 92) == 0;
        SDL_FreeSurface(s);
        ctx.status(ok ? "Saved " + path.filename().string() : "Could not save the photo");
    }

    Capture cap_;
    int index_{0};
    bool on_{false}, tried_{false};
    std::string error_;
    std::vector<Uint8> frame_;
    std::shared_ptr<ui::Texture> tex_;
};

} // namespace

std::unique_ptr<App> make_camera(AppContext& c) { return std::make_unique<Camera>(c); }

} // namespace bswm::apps
