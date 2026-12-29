#include "ground.hpp"

#include <thread>
#include "raylib.h"
#include "external/glad.h"

namespace salvus {
namespace {
constexpr double kEdge[4] = {128, 1024, 8192, 65536};       // as in world.fs
constexpr double kDust = 102.4;                              // width of the track map, m
}

Ground::~Ground() { end(); }

void Ground::end() {
    if (all_.valid()) all_.wait();
    if (fine_.valid()) fine_.wait();
    all_ = {}; fine_ = {};
    ready_ = false;
    world_ = World::Count;
    marks_.clear();
}

std::vector<float> Ground::heights(World w, double mx, double mz, double edge, double finest) {
    std::vector<float> h(size_t(kSize) * kSize);
    const int n = std::max(1, int(std::thread::hardware_concurrency()));
    std::vector<std::thread> crew;
    for (int k = 0; k < n; ++k) crew.emplace_back([&, k] {
        for (int j = k; j < kSize; j += n) for (int i = 0; i < kSize; ++i)
            h[size_t(j) * kSize + size_t(i)] = float(groundHeight(w, mx + ((i + 0.5) / kSize * 2 - 1) * edge, mz + ((j + 0.5) / kSize * 2 - 1) * edge, finest));
    });
    for (std::thread& t : crew) t.join();
    return h;
}

void Ground::begin(World w) {
    end();
    if (!info(w).landable) return;
    world_ = w;
    focus_ = tracksAt_ = {};
    all_ = std::async(std::launch::async, [w] {
        Bake b;
        for (int i = 3; i >= 0; --i) {
            b.level[i] = heights(w, 0, 0, kEdge[i], i ? kEdge[i] / 512 * 0.7 : 0);
            for (float h : b.level[i]) { b.top = std::max(b.top, double(h)); b.low = std::min(b.low, double(h)); }
        }
        return b;
    });
    dust_.assign(size_t(kSize) * kSize, 0);
    dirty_ = true;
}

void Ground::put(int level, const std::vector<float>& h) {
    glBindTexture(GL_TEXTURE_2D, atlas_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, (level & 1) * kSize, (level >> 1) * kSize, kSize, kSize, GL_RED, GL_FLOAT, h.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

bool Ground::ready() {
    auto done = [](std::future<Bake>& f) { return f.valid() && f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; };
    auto make = [](unsigned int& id, GLint kind, int size, GLenum type) {
        if (id) return;
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        glTexImage2D(GL_TEXTURE_2D, 0, kind, size, size, 0, GL_RED, type, nullptr);
        for (GLenum k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, k, GL_LINEAR);
        for (GLenum k : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, k, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
    };
    if (done(all_)) {
        const Bake b = all_.get();
        make(atlas_, GL_R32F, 2 * kSize, GL_FLOAT);
        make(tracks_, GL_R8, kSize, GL_UNSIGNED_BYTE);
        for (int i = 0; i < 4; ++i) put(i, b.level[i]);
        top_ = b.top + 3; low_ = b.low - 3;
        ready_ = true;
    }
    if (ready_ && done(fine_)) {
        const Bake b = fine_.get();
        put(0, b.level[0]);
        focus_ = b.focus;
    }
    if (ready_ && dirty_) {
        glBindTexture(GL_TEXTURE_2D, tracks_);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kSize, kSize, GL_RED, GL_UNSIGNED_BYTE, dust_.data());
        glBindTexture(GL_TEXTURE_2D, 0);
        dirty_ = false;
    }
    return ready_;
}
void Ground::finish() { if (all_.valid()) all_.wait(); ready(); }

void Ground::look(const Vec3& at) {
    if (!ready_ || fine_.valid() || std::hypot(at.x - focus_.x, at.z - focus_.z) < 45 || std::hypot(at.x, at.z) > 40000) return;
    fine_ = std::async(std::launch::async, [w = world_, at] {
        Bake b;
        b.focus = {std::round(at.x), 0, std::round(at.z)};
        b.level[0] = heights(w, b.focus.x, b.focus.z, kEdge[0], 0);
        return b;
    });
}

void Ground::paint(const Vec3& at, double radius) {
    const double cell = kDust / kSize, u = (at.x - tracksAt_.x) / cell + kSize / 2.0, v = (at.z - tracksAt_.z) / cell + kSize / 2.0, r = radius / cell;
    for (int j = std::max(0, int(v - r - 1)); j <= std::min(kSize - 1, int(v + r + 1)); ++j)
        for (int i = std::max(0, int(u - r - 1)); i <= std::min(kSize - 1, int(u + r + 1)); ++i) {
            const double d = std::hypot(i + 0.5 - u, j + 0.5 - v), k = clamp(r + 0.5 - d, 0, 1);
            unsigned char& c = dust_[size_t(j) * kSize + size_t(i)];
            c = std::max(c, (unsigned char)(k * 235));
        }
}
void Ground::mark(const Vec3& at, double radius) {
    if (dust_.empty()) return;
    if (marks_.size() < 200000) marks_.push_back({at, radius});
    if (std::hypot(at.x - tracksAt_.x, at.z - tracksAt_.z) > kDust * 0.36) {     // move the map along and draw it again
        tracksAt_ = {std::round(at.x), 0, std::round(at.z)};
        std::fill(dust_.begin(), dust_.end(), (unsigned char)0);
        for (const Mark& m : marks_) if (std::abs(m.at.x - tracksAt_.x) < 53 && std::abs(m.at.z - tracksAt_.z) < 53) paint(m.at, m.radius);
    } else paint(at, radius);
    dirty_ = true;
}

}  // namespace salvus
