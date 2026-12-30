// The space station: its orbit, its port, and everything that can touch.
#include "salvus/station.hpp"

#include <algorithm>
#include "internal.hpp"

namespace salvus {

namespace station {

const std::vector<Part>& parts() {
    static const std::vector<Part> list = {
        {{-30, 0, 0}, {24, 0, 0}, 2.2},             // the row of modules, port at the front end
        {{-6, 0, -11}, {-6, 0, 11}, 2.2},           // laboratories left and right
        {{-14, 0, 0}, {-14, 9, 0}, 2.2},            // up to the truss
        {{-14, 10.5, -44}, {-14, 10.5, 44}, 2.4},   // the truss that carries the wings
    };
    return list;
}

double rate() {
    const double r = planet::kRadius + kAltitude;
    return std::sqrt(planet::kMu / (r * r * r));
}

Relative look(const Station& s, const Body& b) {
    Relative out;
    const Vec3 nose = b.pos + b.rot.rotate({0, b.totalLength() - b.cg, 0});
    const Vec3 noseSpeed = b.vel + b.rot.rotate(cross(b.spin, Vec3{0, b.totalLength() - b.cg, 0}));
    const Vec3 turning = s.rot.rotate({0, 0, -rate()});
    const Vec3 gap = nose - s.pos;
    const Vec3 at = s.rot.unrotate(gap) - kPort, v = s.rot.unrotate(noseSpeed - s.vel - cross(turning, gap));
    out.range = length(at);
    out.rate = out.range > 1e-6 ? dot(at, v) / out.range : v.x;
    out.ahead = at.x;
    out.right = -at.z;
    out.up = at.y;
    out.speed = {-v.z, v.y, v.x};
    // Square on: nose at the port, belly to the planet
    const Vec3 y = s.rot.unrotate(b.rot.rotate({0, 1, 0})), z = s.rot.unrotate(b.rot.rotate({0, 0, 1}));
    out.pitch = std::atan2(y.y, std::hypot(y.x, y.z));
    out.yaw = std::atan2(-y.z, -y.x);
    const Vec3 level = normalize(cross(y, Vec3{0, 1, 0}), Vec3{0, 0, -1});     // to the pilot's right, level
    const Vec3 over = cross(level, y);
    out.roll = std::atan2(dot(-z, level), dot(-z, over));
    const Vec3 w = b.spin - b.rot.unrotate(turning);
    out.spin = {-w.x, w.z, w.y};
    return out;
}

}  // namespace station
}  // namespace salvus
