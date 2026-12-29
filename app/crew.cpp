#include "crew.hpp"

#include <array>

namespace salvus {
namespace {

// ---- Distances to simple shapes, and ways to melt them together ----------------------

double ball(Vec3 p, Vec3 c, double r) { return length(p - c) - r; }
double egg(Vec3 p, Vec3 c, Vec3 r) {
    p -= c;
    const double k = length(Vec3{p.x / r.x, p.y / r.y, p.z / r.z}), g = length(Vec3{p.x / (r.x * r.x), p.y / (r.y * r.y), p.z / (r.z * r.z)});
    return g > 1e-9 ? k * (k - 1) / g : -std::min({r.x, r.y, r.z});
}
double limb(Vec3 p, Vec3 a, Vec3 b, double ra, double rb) {
    const Vec3 d = b - a;
    const double t = clamp(dot(p - a, d) / dot(d, d), 0, 1);
    return length(p - a - d * t) - lerp(ra, rb, t);
}
double block(Vec3 p, Vec3 c, Vec3 half, double r) {
    p -= c;
    const Vec3 q{std::abs(p.x) - half.x + r, std::abs(p.y) - half.y + r, std::abs(p.z) - half.z + r};
    return length(Vec3{std::max(q.x, 0.0), std::max(q.y, 0.0), std::max(q.z, 0.0)}) + std::min(std::max({q.x, q.y, q.z}), 0.0) - r;
}
double hoop(Vec3 p, Vec3 c, double R, double r) {   // lying flat
    p -= c;
    return std::hypot(std::hypot(p.x, p.z) - R, p.y) - r;
}
double melt(double a, double b, double k) {
    const double h = std::max(k - std::abs(a - b), 0.0) / k;
    return std::min(a, b) - h * h * k * 0.25;
}
double carve(double a, double b, double k) { return -melt(-a, b, k); }     // a without b
Vec3 mirrored(Vec3 p) { p.x = std::abs(p.x); return p; }

Color mix(Color a, Color b, double t) {
    auto m = [&](int x, int y) { return (unsigned char)clamp(lerp(x, y, clamp(t, 0, 1)), 0, 255); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), 255};
}

// ---- Who they are ----------------------------------------------------------------------

struct Face { Color skin, lips, brows, eyes; double wide, jaw, nose, age, stubble; };
const Face kFaces[CrewModels::kPeople] = {
    {{152, 114, 95, 255}, {132, 84, 74, 255}, {26, 20, 17, 255}, {74, 46, 26, 255}, 1.04, 1.24, 1.16, 0.7, 0.50},     // commander
    {{226, 182, 158, 255}, {186, 112, 104, 255}, {104, 72, 48, 255}, {70, 112, 142, 255}, 0.96, 0.92, 0.92, 0.1, 0},  // pilot
    {{206, 164, 132, 255}, {168, 114, 100, 255}, {24, 20, 20, 255}, {52, 34, 24, 255}, 1.05, 1.17, 1.08, 0.4, 0.28},  // engineer
    {{104, 74, 58, 255}, {102, 60, 56, 255}, {16, 12, 12, 255}, {48, 30, 20, 255}, 0.98, 0.95, 1.10, 0.2, 0}};        // specialist

constexpr double kEyeX = 0.0315, kEyeY = 0.006, kEyeZ = -0.0705, kEyeR = 0.0125;

double headShape(Vec3 p, const Face& f) {
    const Vec3 q = mirrored(p);
    double d = egg(p, {0, 0.034, 0.012}, {0.074 * f.wide, 0.083, 0.094});
    d = melt(d, egg(p, {0, -0.034, -0.022}, {0.055 * f.wide * f.jaw, 0.066, 0.064}), 0.045);
    d = melt(d, ball(p, {0, -0.090, -0.064}, 0.0175 * f.jaw), 0.030);                                  // chin
    d = melt(d, ball(q, {0.038 * f.wide, -0.016, -0.054}, 0.026), 0.028);                             // cheekbones
    d = melt(d, limb(q, {0.012, 0.026, -0.080}, {0.044, 0.026, -0.066}, 0.0085, 0.006), 0.014);       // brow
    d = carve(d, ball(q, {kEyeX, kEyeY - 0.002, -0.097}, 0.0165), 0.016);                             // sockets
    d = melt(d, ball(q, {kEyeX, kEyeY, kEyeZ}, 0.0150), 0.006);
    d = carve(d, egg(q, {kEyeX, kEyeY, -0.0865}, {0.0128, 0.0058, 0.0130}), 0.0015);                  // between the lids
    d = melt(d, limb(p, {0, 0.014, -0.081}, {0, -0.020, -0.0985}, 0.0058, 0.0090 * f.nose), 0.010);   // nose
    d = melt(d, ball(p, {0, -0.0245, -0.1005}, 0.0092 * f.nose), 0.007);
    d = melt(d, ball(q, {0.0098 * f.nose, -0.0275, -0.0915}, 0.0066 * f.nose), 0.006);
    d = carve(d, egg(q, {0.0055 * f.nose, -0.0345, -0.0945}, {0.0030, 0.0036, 0.0048}), 0.002);
    d = melt(d, egg(p, {0, -0.0565, -0.0800}, {0.026, 0.017, 0.0120}), 0.012);                        // mouth
    d = melt(d, limb(q, {0.004, -0.0515, -0.0905}, {0.021, -0.0555, -0.0815}, 0.0040, 0.0018), 0.004);
    d = melt(d, limb(q, {0.0, -0.0625, -0.0895}, {0.019, -0.0580, -0.0815}, 0.0050, 0.0020), 0.004);
    d = carve(d, limb(q, {0, -0.0572, -0.0965}, {0.0215, -0.0572, -0.0855}, 0.0020, 0.0012), 0.0025);
    if (f.age > 0) d = carve(d, limb(q, {0.0165, -0.030, -0.0935}, {0.029, -0.055, -0.080}, 0.0012, 0.0010), 0.006 * f.age + 0.001);
    d = melt(d, limb(p, {0, -0.06, 0.010}, {0, -0.17, 0.020}, 0.050, 0.055), 0.03);                   // neck
    // The cap with the earphones, all round the face
    const double edge = std::hypot(p.x / 0.92, (p.y + 0.012) / 1.18) - 0.0605 * (0.5 + 0.5 * f.wide);
    const double rim = std::max(-edge, p.z + 0.012);
    const double cap = std::max(d - 0.0048, std::min(rim, 0.05));
    d = std::min(d, cap);
    d = melt(d, egg(q, {0.074 * f.wide, -0.006, 0.006}, {0.016, 0.034, 0.030}), 0.006);
    return d;
}
double capEdge(Vec3 p, const Face& f) { return std::max(std::hypot(p.x / 0.92, (p.y + 0.012) / 1.18) - 0.0605 * (0.5 + 0.5 * f.wide), p.z + 0.012); }   // > 0 under the cap
Paint headLook(Vec3 p, const Face& f) {
    const Color cap{34, 36, 41, 255};
    if (p.z > -0.004 || p.y < -0.115) return paint(cap.r, cap.g, cap.b, kCloth, 0.85f);
    const double x = std::abs(p.x);
    Color c = f.skin;
    const Color red{(unsigned char)std::min(255, f.skin.r + 14), (unsigned char)(f.skin.g * 0.80), (unsigned char)(f.skin.b * 0.78), 255};
    c = mix(c, red, 0.28 * smoothstep(0.034, 0.006, length(Vec3{x - 0.040, p.y + 0.022, 0})) + 0.25 * smoothstep(0.018, 0.006, length(Vec3{x, p.y + 0.026, p.z + 0.100})));
    c = mix(c, f.brows, f.stubble * smoothstep(-0.030, -0.052, p.y - 0.25 * std::max(0.0, x - 0.02)) * (0.75 + 0.25 * std::sin(p.x * 9000) * std::sin(p.y * 8000)));
    // Lips, and the dark line between them that opens when they speak
    const double lip = length(Vec3{x / 0.0235, (p.y + 0.0572) / (0.0098 * (1 - 0.55 * std::pow(clamp(x / 0.0235, 0, 1), 2))), 0});
    if (p.z < -0.070) {
        c = mix(c, f.lips, smoothstep(1.12, 0.86, lip) * 0.85);
        c = mix(c, {46, 16, 16, 255}, smoothstep(0.0026, 0.0010, std::abs(p.y + 0.0572)) * smoothstep(0.0235, 0.0200, x));
    }
    // Brows
    const double arch = 0.0268 + 0.0045 * std::sin(clamp((x - 0.012) / 0.036, 0, 1) * 2.4);
    c = mix(c, f.brows, 0.88 * smoothstep(f.stubble > 0 ? 0.0058 : 0.0044, 0.0022, std::abs(p.y - arch)) * smoothstep(0.010, 0.015, x) * smoothstep(0.050, 0.043, x));
    // Lashes along the opening of the eye
    const double eye = length(Vec3{(x - kEyeX) / 0.0138, (p.y - kEyeY) / 0.0068, 0});
    if (p.z < -0.066) c = mix(c, {34, 22, 18, 255}, 0.8 * smoothstep(0.24, 0.05, std::abs(eye - 1.0)) * (p.y > kEyeY ? 1.0 : 0.35));
    // Nostrils
    if (length(Vec3{x - 0.0058, p.y + 0.0340, 0}) < 0.0030 && p.z < -0.088) c = mix(c, {30, 14, 12, 255}, 0.8);
    c = mix(c, cap, smoothstep(-0.0015, 0.0015, capEdge(p, f)));      // blended, so the edge is clean
    return paint(c.r, c.g, c.b, kSkin, 0.46f);
}

// ---- The suit --------------------------------------------------------------------------

const Paint kSuit = paint(62, 76, 100, kCloth, 0.82f), kYoke = paint(206, 209, 212, kCloth, 0.80f), kGlove = paint(40, 43, 49, kCloth, 0.75f);
const Paint kStrap = paint(118, 123, 131, kCloth, 0.8f), kMetal = paint(150, 154, 160, kPart, 0.30f, 0.9f), kShell = paint(222, 224, 226, kPart, 0.26f);
const Paint kBuckle = paint(70, 73, 78, kPart, 0.35f, 0.8f);

double torsoShape(Vec3 p) {
    const Vec3 q = mirrored(p);
    double d = egg(p, {0, 0.00, 0.0}, {0.172, 0.120, 0.128});
    d = melt(d, egg(p, {0, 0.17, 0.0}, {0.152, 0.170, 0.118}), 0.08);
    d = melt(d, egg(p, {0, 0.335, 0.005}, {0.178, 0.155, 0.130}), 0.07);
    d = melt(d, limb(q, {0.05, 0.455, 0.015}, {0.190, 0.420, 0.010}, 0.075, 0.070), 0.06);
    d -= 0.0018 * std::sin(p.y * 95 + 1.5 * std::sin(p.x * 22)) * smoothstep(0.24, 0.10, p.y);        // creases at the waist
    d = melt(d, limb(p, {0, 0.46, 0.0}, {0, 0.525, -0.004}, 0.098, 0.092), 0.03);
    d = std::min(d, hoop(p, {0, 0.532, -0.004}, 0.098, 0.0125));                                       // neck ring
    return d;
}
// Where a ray from inside leaves a shape, and which way is out there
template <class F> Vec3 onto(const F& f, Vec3 from, Vec3 way) {
    double lo = 0, hi = 0.35;
    for (int i = 0; i < 30; ++i) { const double m = (lo + hi) / 2; (f(from + way * m) < 0 ? lo : hi) = m; }
    return from + way * lo;
}
template <class F> Vec3 slopeOf(const F& f, Vec3 p) {
    const double e = 0.002;
    return normalize(Vec3{f(p + Vec3{e, 0, 0}) - f(p - Vec3{e, 0, 0}), f(p + Vec3{0, e, 0}) - f(p - Vec3{0, e, 0}), f(p + Vec3{0, 0, e}) - f(p - Vec3{0, 0, e})});
}
// A flat strap along points on a surface
void band(MeshBuilder& b, const std::vector<Vec3>& at, const std::vector<Vec3>& out, double half, double thick, const Paint& p) {
    auto side = [&](size_t i) { return normalize(cross(at[std::min(i + 1, at.size() - 1)] - at[i ? i - 1 : 0], out[i])) * half; };
    for (size_t i = 0; i + 1 < at.size(); ++i) {
        const Vec3 s0 = side(i), s1 = side(i + 1), a = at[i] + out[i] * thick, c = at[i + 1] + out[i + 1] * thick, in0 = out[i] * (-0.012), in1 = out[i + 1] * (-0.012);
        const Vec3 q[4] = {a - s0, a + s0, c + s1, c - s1}, n[4] = {out[i], out[i], out[i + 1], out[i + 1]};
        for (int k : {0, 1, 2, 0, 2, 3}) b.vertexAt(q[k], n[k], q[k].x, q[k].y, p);
        b.quad(a - s0, c - s1, c - s1 + in1, a - s0 + in0, p);
        b.quad(a + s0, c + s1, c + s1 + in1, a + s0 + in0, p);
    }
}

double gloveShape(Vec3 p, bool pointing) {      // right hand, fingers along -y, palm facing +z, thumb on -x
    double d = block(p, {0, -0.048, 0}, {0.041, 0.047, 0.016}, 0.014);
    d = melt(d, limb(p, {0, 0.03, 0}, {0, -0.015, 0}, 0.036, 0.031), 0.02);
    for (int i = 0; i < 4; ++i) {
        const double x = -0.0305 + i * 0.0205, len = i == 0 ? 0.92 : i == 3 ? 0.80 : 1.0;
        const double bend = pointing ? (i == 0 ? 0.06 : 1.25) : 0.42 + 0.06 * i;
        Vec3 a{x, -0.090 - (i == 1 || i == 2 ? 0.004 : 0), 0};
        double turn = bend * 0.7;
        for (double l : {0.036, 0.026, 0.021}) {
            const Vec3 b = a + Vec3{0, -std::cos(turn), std::sin(turn)} * (l * len);
            d = melt(d, limb(p, a, b, 0.0112, 0.0102), 0.006);
            a = b; turn += bend;
        }
    }
    d = melt(d, limb(p, {-0.030, -0.030, 0.006}, {-0.056, -0.066, 0.020}, 0.0145, 0.0125), 0.012);
    d = melt(d, limb(p, {-0.056, -0.066, 0.020}, {pointing ? -0.036 : -0.058, -0.096, 0.032}, 0.0122, 0.0105), 0.006);
    return d;
}

Quat facing(Vec3 along, Vec3 front) { return lookAlong(-along, front); }   // local -y runs along, local +z shows front

}  // namespace

// ---- Turning distances into meshes --------------------------------------------------------

Mesh sculpt(Vec3 low, Vec3 high, double step, const std::function<double(Vec3)>& f, const std::function<Paint(Vec3)>& look) {
    const int nx = int(std::ceil((high.x - low.x) / step)) + 1, ny = int(std::ceil((high.y - low.y) / step)) + 1, nz = int(std::ceil((high.z - low.z) / step)) + 1;
    auto id = [&](int x, int y, int z) { return size_t((z * ny + y) * nx + x); };
    std::vector<float> v(size_t(nx) * size_t(ny) * size_t(nz));
    for (int z = 0; z < nz; ++z) for (int y = 0; y < ny; ++y) for (int x = 0; x < nx; ++x) v[id(x, y, z)] = float(f(low + Vec3{x * step, y * step, z * step}));
    // One point in every cell that the surface passes through, in the middle of its crossings
    std::vector<int> cell(v.size(), -1);
    struct Point { Vec3 pos, normal; Paint look; };
    std::vector<Point> points;
    for (int z = 0; z + 1 < nz; ++z) for (int y = 0; y + 1 < ny; ++y) for (int x = 0; x + 1 < nx; ++x) {
        Vec3 sum;
        int n = 0;
        for (int e = 0; e < 12; ++e) {
            const int axis = e / 4, i = e & 1, j = (e >> 1) & 1;
            int a[3], b[3];
            a[axis] = 0; b[axis] = 1;
            a[(axis + 1) % 3] = b[(axis + 1) % 3] = i;
            a[(axis + 2) % 3] = b[(axis + 2) % 3] = j;
            const double p = v[id(x + a[0], y + a[1], z + a[2])], q = v[id(x + b[0], y + b[1], z + b[2])];
            if ((p < 0) == (q < 0)) continue;
            const double t = p / (p - q);
            sum += lerp(Vec3{double(a[0]), double(a[1]), double(a[2])}, Vec3{double(b[0]), double(b[1]), double(b[2])}, t);
            ++n;
        }
        if (!n) continue;
        const Vec3 at = low + (Vec3{double(x), double(y), double(z)} + sum / n) * step;
        const double e = step * 0.35;
        const Vec3 g{f(at + Vec3{e, 0, 0}) - f(at - Vec3{e, 0, 0}), f(at + Vec3{0, e, 0}) - f(at - Vec3{0, e, 0}), f(at + Vec3{0, 0, e}) - f(at - Vec3{0, 0, e})};
        cell[id(x, y, z)] = int(points.size());
        points.push_back({at, normalize(g), look(at)});
    }
    MeshBuilder b;
    auto face = [&](const Point& p, const Point& q, const Point& r) {
        const bool same = p.look.surface == q.look.surface && q.look.surface == r.look.surface;
        const Paint all = same ? p.look : look((p.pos + q.pos + r.pos) / 3);
        for (const Point* k : {&p, &q, &r}) b.vertexAt(k->pos, k->normal, k->pos.x, k->pos.y, same ? k->look : all);
    };
    for (int z = 1; z + 1 < nz; ++z) for (int y = 1; y + 1 < ny; ++y) for (int x = 1; x + 1 < nx; ++x) for (int axis = 0; axis < 3; ++axis) {
        const int d[3] = {axis == 0, axis == 1, axis == 2};
        if ((v[id(x, y, z)] < 0) == (v[id(x + d[0], y + d[1], z + d[2])] < 0)) continue;
        const int u[3] = {axis == 1, axis == 2, axis == 0}, w[3] = {axis == 2, axis == 0, axis == 1};   // the other two axes
        const int c[4] = {cell[id(x, y, z)], cell[id(x - u[0], y - u[1], z - u[2])], cell[id(x - u[0] - w[0], y - u[1] - w[1], z - u[2] - w[2])], cell[id(x - w[0], y - w[1], z - w[2])]};
        if (c[0] < 0 || c[1] < 0 || c[2] < 0 || c[3] < 0) continue;
        face(points[size_t(c[0])], points[size_t(c[1])], points[size_t(c[2])]);
        face(points[size_t(c[0])], points[size_t(c[2])], points[size_t(c[3])]);
    }
    return b.upload();
}

void softBox(MeshBuilder& b, Vec3 c, Vec3 h, double r, const Paint& p, Quat turn) {
    r = std::min({r, h.x, h.y, h.z});
    const double half[3] = {h.x, h.y, h.z};
    const double steps[8] = {-1, -0.70, -0.35, 0, 0, 0.35, 0.70, 1};      // of the radius, from each edge
    auto along = [&](double size, int i) { return i < 4 ? -size + r * (1 + steps[i]) : size - r * (1 - steps[i]); };
    for (int axis = 0; axis < 3; ++axis) for (double side : {-1.0, 1.0}) {
        const int u = (axis + 1) % 3, w = (axis + 2) % 3;
        auto put = [&](int i, int j) {
            double q[3];
            q[axis] = side * half[axis]; q[u] = along(half[u], i); q[w] = along(half[w], j);
            const Vec3 at{q[0], q[1], q[2]};
            const Vec3 core{clamp(at.x, r - h.x, h.x - r), clamp(at.y, r - h.y, h.y - r), clamp(at.z, r - h.z, h.z - r)};
            const Vec3 n = normalize(at - core);
            b.vertexAt(c + turn.rotate(core + n * r), turn.rotate(n), q[u], q[w], p);
        };
        for (int i = 0; i < 7; ++i) for (int j = 0; j < 7; ++j) {
            put(i, j); put(i + 1, j); put(i + 1, j + 1);
            put(i, j); put(i + 1, j + 1); put(i, j + 1);
        }
    }
}

// ---- Models --------------------------------------------------------------------------------

void CrewModels::load() {
    for (int i = 0; i < kPeople; ++i) {
        const Face& f = kFaces[i];
        head_[i] = sculpt({-0.105, -0.160, -0.122}, {0.105, 0.130, 0.120}, 0.0028, [&](Vec3 p) { return headShape(p, f); }, [&](Vec3 p) { return headLook(p, f); });
        MeshBuilder b;
        b.sphere({}, kEyeR, {f.eyes, 0, 0.06f, Surface(kEye)}, 20);
        eye_[i] = b.upload();
        // Upper lid: a quarter of a slightly larger ball, hinged on the corners of the eye
        const Color c = mix(f.skin, {60, 30, 24, 255}, 0.18);
        const Paint lid = paint(c.r, c.g, c.b, kPart, 0.5f);
        auto at = [](int u, int v) {
            const double a = kPi * u / 16, e = kPi * 0.62 * v / 8;
            return Vec3{std::cos(a), std::sin(a) * std::sin(e), -std::sin(a) * std::cos(e)};
        };
        for (int u = 0; u < 16; ++u) for (int v = 0; v < 8; ++v)
            for (const Vec3& n : {at(u, v), at(u + 1, v), at(u + 1, v + 1), at(u, v), at(u + 1, v + 1), at(u, v + 1)}) b.vertexAt(n * (kEyeR + 0.0009), n, 0, 0, lid);
        lid_[i] = b.upload();
    }
    // Helmet: a shell with a wide opening, and the clear visor over it
    auto outer = [](Vec3 p) { return melt(egg(p, {0, 0.012, 0.012}, {0.148, 0.160, 0.160}), limb(p, {0, -0.10, 0.004}, {0, -0.165, 0.0}, 0.105, 0.100), 0.05); };
    auto opening = [](Vec3 p) { return block(p, {0, -0.002, -0.15}, {0.118, 0.094, 0.125}, 0.070); };
    helmet_ = sculpt({-0.17, -0.19, -0.175}, {0.17, 0.19, 0.19}, 0.0055,
        [&](Vec3 p) {
            const double o = outer(p);
            double d = std::max({o, -(o + 0.013), -opening(p)});
            d = std::min(d, hoop(p, {0, -0.158, 0.002}, 0.106, 0.010));
            return std::max(d, -(p.y + 0.170));
        },
        [&](Vec3 p) {
            if (p.y < -0.144) return kMetal;
            if (outer(p) < -0.006) return paint(44, 47, 53, kCloth, 0.9f);
            return kShell;
        });
    {   // A dark rim round the opening, and a stripe over the top
        MeshBuilder b;
        const Paint dark = paint(30, 32, 36, kPart, 0.3f);
        std::vector<Vec3> rim, stripe, out;
        for (int i = 0; i <= 96; ++i) {
            const double e = 2 * kPi * i / 96;
            rim.push_back(onto(outer, {(std::cos(e) > 0 ? 1 : -1) * 0.048 + 0.070 * std::cos(e), (std::sin(e) > 0 ? 1 : -1) * 0.024 - 0.002 + 0.070 * std::sin(e), 0.0}, {0, 0, -1}));
        }
        b.pipe(rim, 0.0085, dark, 12);
        for (int i = 0; i <= 48; ++i) {
            const double e = lerp(0.62, 3.75, i / 48.0);
            const Vec3 d{0, std::sin(e), -std::cos(e)};
            stripe.push_back(onto(outer, {0, 0, 0}, d));
            out.push_back(slopeOf(outer, stripe.back()));
        }
        band(b, stripe, out, 0.017, 0.0022, dark);
        trim_ = b.upload();
        // The harness: over both shoulders, and round the lap
        std::vector<Vec3> path, away;
        auto lay = [&](Vec3 from, Vec3 way) { path.push_back(onto(torsoShape, from, way)); away.push_back(slopeOf(torsoShape, path.back())); };
        for (double s : {-1.0, 1.0}) {
            path.clear(); away.clear();
            for (int i = 0; i <= 30; ++i) { const double y = lerp(0.095, 0.40, i / 30.0); lay({s * lerp(0.026, 0.100, smoothstep(0.09, 0.44, y)), y, 0}, {0, 0, -1}); }
            for (int i = 1; i <= 24; ++i) { const double e = kPi * 0.95 * i / 24; lay({s * 0.103, 0.40, 0.005}, {0, std::sin(e), -std::cos(e)}); }
            band(b, path, away, 0.0215, 0.0045, kStrap);
        }
        path.clear(); away.clear();
        for (int i = 0; i <= 40; ++i) { const double e = lerp(-1.75, 1.75, i / 40.0); lay({0, 0.080 + 0.020 * e * e, 0}, {std::sin(e), 0, -std::cos(e)}); }
        band(b, path, away, 0.0215, 0.0045, kStrap);
        harness_ = b.upload();
    }
    {   // The visor is a single clear skin stretched over the opening
        MeshBuilder b;
        constexpr int kAcross = 40, kUp = 32;
        auto at = [&](int i, int j) {
            // A square grid pressed into the rounded shape of the opening
            const double u = 2.0 * i / kAcross - 1, v = 2.0 * j / kUp - 1, e = std::pow(std::pow(std::abs(u), 5) + std::pow(std::abs(v), 5), 0.2), m = std::max(std::abs(u), std::abs(v));
            const double k = e > 1e-6 ? m / e : 1;
            return onto(outer, {u * k * 0.117, -0.002 + v * k * 0.093, 0}, {0, 0, -1});
        };
        for (int i = 0; i < kAcross; ++i) for (int j = 0; j < kUp; ++j)
            for (const Vec3& p : {at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i, j + 1)}) b.vertexAt(p, slopeOf(outer, p), 0, 0, paint(255, 255, 255, kVisor, 0.02f));
        visor_ = b.upload();
    }

    torso_ = sculpt({-0.29, -0.14, -0.16}, {0.29, 0.56, 0.16}, 0.0068,
        [](Vec3 p) {
            double d = torsoShape(p);
            d = melt(d, block(p, {0, 0.092, -0.128}, {0.036, 0.036, 0.016}, 0.012), 0.004);                 // buckle
            d = melt(d, block(p, {0.0, 0.245, -0.128}, {0.030, 0.024, 0.012}, 0.008), 0.006);               // chest connector
            return d;
        },
        [](Vec3 p) {
            if (block(p, {0, 0.092, -0.128}, {0.036, 0.036, 0.016}, 0.012) < 0.005) return kBuckle;
            if (block(p, {0, 0.245, -0.128}, {0.030, 0.024, 0.012}, 0.008) < 0.005) return kMetal;
            if (p.y > 0.517) return kMetal;
            Paint cloth = kSuit;
            cloth.color = mix(kSuit.color, kYoke.color, smoothstep(-0.007, 0.007, p.y - 0.385 + 0.12 * std::abs(p.x)));
            return cloth;
        });
    upperArm_ = sculpt({-0.09, -0.36, -0.09}, {0.09, 0.08, 0.09}, 0.0065,
        [](Vec3 p) {
            double d = limb(p, {}, {0, -0.285, 0}, 0.071, 0.056);
            d = melt(d, ball(p, {0, -0.285, 0}, 0.058), 0.03);
            return d - 0.0022 * std::sin(p.y * 120) * smoothstep(-0.20, -0.27, p.y);
        },
        [](Vec3 p) { return p.y > -0.055 ? kYoke : p.y > -0.075 ? paint(34, 37, 43, kCloth, 0.8f) : kSuit; });
    foreArm_ = sculpt({-0.08, -0.29, -0.08}, {0.08, 0.07, 0.08}, 0.0060,
        [](Vec3 p) {
            double d = limb(p, {}, {0, -0.225, 0}, 0.055, 0.043);
            d -= 0.0018 * std::sin(p.y * 130) * smoothstep(-0.10, -0.03, p.y);
            return std::min(d, hoop(p, {0, -0.232, 0}, 0.040, 0.010));
        },
        [](Vec3 p) { return p.y < -0.219 ? kMetal : kSuit; });
    thigh_ = sculpt({-0.12, -0.55, -0.12}, {0.12, 0.12, 0.12}, 0.0085,
        [](Vec3 p) {
            double d = melt(limb(p, {}, {0, -0.43, 0}, 0.098, 0.072), ball(p, {0, -0.435, 0}, 0.076), 0.03);
            d = std::min(d, block(p, {0, -0.25, -0.080}, {0.052, 0.072, 0.018}, 0.010));                      // checklist pocket
            return d - 0.0022 * std::sin(p.y * 85) * (smoothstep(-0.16, -0.04, p.y) + smoothstep(-0.36, -0.42, p.y));
        },
        [](Vec3 p) { return block(p, {0, -0.25, -0.080}, {0.052, 0.072, 0.018}, 0.010) < 0.004 && p.z < -0.088 ? paint(188, 192, 196, kCloth, 0.8f) : kSuit; });
    shin_ = sculpt({-0.11, -0.56, -0.22}, {0.11, 0.10, 0.11}, 0.0085,
        [](Vec3 p) {
            double d = limb(p, {}, {0, -0.38, 0}, 0.072, 0.054);
            d = melt(d, limb(p, {0, -0.40, 0.0}, {0, -0.455, 0.0}, 0.060, 0.056), 0.02);
            return melt(d, block(p, {0, -0.475, -0.055}, {0.050, 0.040, 0.128}, 0.034), 0.03);
        },
        [](Vec3 p) { return p.y < -0.365 ? kGlove : kSuit; });
    for (int side = 0; side < 2; ++side) for (bool pointing : {false, true}) {
        const double s = side ? 1 : -1;
        (pointing ? point_ : relaxed_)[side] = sculpt({-0.085, -0.195, -0.045}, {0.085, 0.045, 0.095}, 0.0034,
            [&](Vec3 p) { p.x *= s; return gloveShape(p, pointing); },
            [&](Vec3 p) { return p.y > -0.004 ? kMetal : p.z > 0.012 ? paint(58, 62, 70, kCloth, 0.9f) : kGlove; });
    }
}

// ---- Moving ---------------------------------------------------------------------------------

namespace {
constexpr Vec3 kNeck{0, 0.53, -0.004}, kHeadUp{0, 0.180, -0.004};
Quat torsoTurn(const Person& p) { return axisAngle({0, 0, 1}, -p.roll * 0.3) * axisAngle({1, 0, 0}, -p.leaning); }
Vec3 headPlace(const Person& p) { return p.seat + torsoTurn(p).rotate(kNeck + kHeadUp); }

void spring(double& x, double& v, double to, double stiff, double dt) {      // no overshoot
    const double e = std::exp(-stiff * dt), d = x - to, k = (v + stiff * d) * dt;
    v = (v - stiff * k) * e;
    x = to + (d + k) * e;
}
void aims(const Person& p, double& yaw, double& pitch) {
    const Vec3 d = normalize(p.lookAt - headPlace(p), {0, 0, -1});
    yaw = std::atan2(-d.x, -d.z);
    pitch = std::asin(clamp(d.y, -1, 1));
}
}  // namespace

void Person::settle() {
    for (int i = 0; i < 2; ++i) { handAt[i] = hand[i].at; handSpeed[i] = {}; fingers[i] = hand[i].fingers; palm[i] = hand[i].palm; }
    leaning = lean; sway = swaySpeed = {};
    aims(*this, yaw, pitch);
    yaw = clamp(yaw, -1, 1) * 0.8; pitch = clamp(pitch, -0.6, 0.5) * 0.8;
    yawSpeed = pitchSpeed = 0;
}

void Person::update(double dt, const Vec3& weight) {
    if (dt <= 0) return;
    clock += dt;
    double toYaw, toPitch;
    aims(*this, toYaw, toPitch);
    const double awake = 1 - limp;
    // Eyes jump there first, the head follows most of the way
    const double quick = 1 - std::exp(-dt * 22);
    spring(yaw, yawSpeed, clamp(toYaw * 0.82, -0.95, 0.95) * awake, 6.5, dt);
    spring(pitch, pitchSpeed, clamp(toPitch * 0.75, -0.55, 0.45) * awake - 0.45 * limp, 6.5, dt);
    eyeYaw += (clamp(toYaw - yaw, -0.55, 0.55) - eyeYaw) * quick;
    eyePitch += (clamp(toPitch - pitch, -0.40, 0.35) - eyePitch) * quick;
    roll += (limp * 0.35 - roll) * (1 - std::exp(-dt * 2));
    leaning += (lean - leaning) * (1 - std::exp(-dt * 3.5));
    worry += (tension - worry) * (1 - std::exp(-dt * 2.5));

    // The head on its neck: pushed by a change of weight, pulled back by the muscles
    const int parts = std::max(1, int(std::ceil(dt / 0.01)));
    for (int i = 0; i < parts; ++i) {
        const double h = dt / parts;
        const Vec3 pull = weight * 0.9 - sway * 150.0 - swaySpeed * 15.0;
        swaySpeed += pull * h;
        sway += swaySpeed * h;
    }
    for (double* k : {&sway.x, &sway.y, &sway.z}) *k = clamp(*k, -0.045, 0.045);

    for (int i = 0; i < 2; ++i) {
        // Hands without weight on them drift up, heavy ones move slower
        const double load = length(weight), free = (1 - smoothstep(0.05, 0.4, load)) * (hand[i].pointing ? 0 : 1);
        const double s = i ? 1 : -1;
        const Vec3 drift = Vec3{s * 0.035, 0.12 + 0.018 * std::sin(clock * 0.9 + i * 2 + seat.x * 3), -0.03 + 0.015 * std::sin(clock * 0.7 + i)} * (hand[i].at.y < seat.y + 0.20 && std::abs(hand[i].at.x - seat.x) < 0.2 ? free : 0);
        const Vec3 to = limp > 0.5 ? seat + Vec3{s * 0.24, 0.02, -0.16} + drift : hand[i].at + drift;
        const double stiff = (hand[i].pointing ? 9.0 : 6.5) / (1 + 0.10 * std::max(0.0, load - 1));
        double* at[3] = {&handAt[i].x, &handAt[i].y, &handAt[i].z};
        double* speed[3] = {&handSpeed[i].x, &handSpeed[i].y, &handSpeed[i].z};
        const double goal[3] = {to.x, to.y, to.z};
        for (int k = 0; k < 3; ++k) spring(*at[k], *speed[k], goal[k], stiff, dt);
        const double turn = 1 - std::exp(-dt * 8);
        fingers[i] = normalize(lerp(fingers[i], hand[i].fingers, turn));
        palm[i] = normalize(lerp(palm[i], hand[i].palm, turn), {0, -1, 0});
    }

    // Blinking and speech
    nextBlink -= dt * (1 + tension);
    if (nextBlink < 0) nextBlink = 2.2 + 2.4 * std::abs(std::sin(clock * 12.9898 + seat.x * 78.233));
    const double shut = nextBlink < 0.16 ? std::sin(kPi * nextBlink / 0.16) : 0;
    blink = std::max({shut, limp, 0.12 * smoothstep(3, 7, length(weight))});
    const double syllables = 0.5 + 0.5 * std::sin(clock * 21 + 2.2 * std::sin(clock * 6.3));
    const double open = talking * (0.18 + 0.82 * syllables * (0.55 + 0.45 * std::sin(clock * 8.7))) + 0.12 * worry * (0.5 + 0.5 * std::sin(clock * 3.6));
    jaw += (clamp(open, 0, 1) - jaw) * (1 - std::exp(-dt * 30));
}

void CrewModels::add(const Person& p, int who, double rattle, Interior& room) const {
    auto item = [&](const Mesh& m, Vec3 at, Quat q) -> Interior::Item& { room.items.push_back({&m, at, q, 0, true, {}}); return room.items.back(); };
    auto shiver = [&](double k) { const double t = p.clock * 71 + k * 7 + who * 13; return Vec3{std::sin(t), std::sin(t * 1.31 + 1), std::sin(t * 0.83 + 2)} * (rattle * 0.0016); };
    const double breath = 0.5 + 0.5 * std::sin(p.clock * lerp(1.4, 3.6, p.worry) + who * 1.7);
    const Quat body = torsoTurn(p) * axisAngle({1, 0, 0}, 0.008 * breath);
    const Vec3 hips = p.seat + shiver(0);
    item(torso_, hips, body);
    item(harness_, hips, body);

    // Head, turning with the helmet. A jolt tips it.
    const Quat turn = body * axisAngle({0, 0, 1}, -p.roll - p.sway.x * 3.0) * axisAngle({0, 1, 0}, p.yaw) * axisAngle({1, 0, 0}, p.pitch + p.sway.z * 2.2 + p.sway.y * 1.2);
    const Vec3 neck = hips + body.rotate(kNeck);
    const Vec3 head = neck + body.rotate(kHeadUp * 0.45) + turn.rotate(kHeadUp * 0.55) + p.sway * 0.5 + shiver(1);
    Interior::Item& face = item(head_[who], head, turn);
    face.face = {p.jaw, clamp(p.worry * 1.1 - 0.1, 0, 1) + p.talking * 0.25, p.worry * 0.9};
    for (double s : {-1.0, 1.0}) {
        const Vec3 at = head + turn.rotate({s * kEyeX, kEyeY, kEyeZ});
        item(eye_[who], at, turn * axisAngle({0, 1, 0}, p.eyeYaw) * axisAngle({1, 0, 0}, p.eyePitch)).castsShadow = false;
        // Wide open when worried, nearly shut in a blink
        const double lift = lerp(0.24 + 0.12 * p.worry + p.eyePitch * 0.5, -0.30, p.blink);
        item(lid_[who], at, turn * axisAngle({1, 0, 0}, lift)).castsShadow = false;
    }
    item(helmet_, head, turn);
    item(trim_, head, turn);
    room.glass.push_back({&visor_, head, turn, 0, false, {}});

    constexpr double kUpper = 0.285, kFore = 0.250;
    for (int i = 0; i < 2; ++i) {
        const double s = i ? 1 : -1;
        const bool pointing = p.hand[i].pointing;
        const Vec3 shoulder = hips + body.rotate({s * 0.200, 0.415, 0.005});
        Vec3 wrist = p.handAt[i] - p.fingers[i] * (pointing ? 0.172 : 0.070) + shiver(2 + i);
        const Vec3 to = wrist - shoulder;
        const double far = clamp(length(to), 0.12, kUpper + kFore - 0.004);
        const Vec3 d = normalize(to);
        wrist = shoulder + d * far;
        const double x = (far * far + kUpper * kUpper - kFore * kFore) / (2 * far), h = std::sqrt(std::max(0.0, kUpper * kUpper - x * x));
        const Vec3 pole = normalize(reject(Vec3{s * 0.55, -1, 0.15}, d));
        const Vec3 elbow = shoulder + d * x + pole * h;
        item(upperArm_, shoulder, facing(normalize(elbow - shoulder), {0, 0, 1}));
        item(foreArm_, elbow, facing(normalize(wrist - elbow), {0, 0, 1}));
        item((pointing ? point_ : relaxed_)[i], wrist, facing(p.fingers[i], p.palm[i]));

        const Vec3 hip = p.seat + Vec3{s * 0.092, -0.022, -0.040}, knee = p.seat + Vec3{s * 0.135, 0.055, -0.470} + shiver(4 + i), ankle = p.seat + Vec3{s * 0.135, -0.330, -0.520};
        item(thigh_, hip, facing(normalize(knee - hip), {0, -1, 0}));
        item(shin_, knee, facing(normalize(ankle - knee), {0, 0, 1}));
    }
}

}  // namespace salvus
