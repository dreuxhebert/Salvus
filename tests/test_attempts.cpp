// The recording of the AI's attempts: reading it, and moving smoothly between its moments.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include "attempts.hpp"
#include "doctest.h"

using namespace salvus;

namespace {
// Two rockets falling 10 m/s, five pictures a second. The first stands after 0.5 s, the second is gone after 0.3 s
std::string recording(size_t cut = 0) {
    std::string s("SALVUS-ATTEMPTS1", 16);
    auto put = [&](const void* p, size_t n) { s.append(static_cast<const char*>(p), n); };
    const int32_t head[3] = {1, 2, int(sizeof(Attempts::Pose) / 4)}, moments = 4;
    const float gap = 0.2f;
    const double about[3] = {1000, 50, 60};
    put(head, sizeof head); put(&gap, 4); put(about, sizeof about); put(&moments, 4);
    const Attempts::End ends[2] = {{0.5f, 90, 1, 3, 2}, {0.3f, 1, 0, 50, 90}};
    put(ends, sizeof ends);
    for (int i = 0; i < moments; ++i) for (int k = 0; k < 2; ++k) {
        const float t = std::min(float(i) * gap, ends[k].time);
        Attempts::Pose p{};
        p.pos[0] = float(k) * 30; p.pos[1] = 20 - 10 * t; p.vel[1] = -10; p.rot[3] = 1; p.cg = 15; p.engines[0] = 1;
        p.state = float(i) * gap >= ends[k].time ? float(k + 1) : 0;
        put(&p, sizeof p);
    }
    s.resize(s.size() - cut);
    const std::string path = (std::filesystem::temp_directory_path() / "salvus-test.flights").string();
    std::ofstream(path, std::ios::binary) << s;
    return path;
}
}  // namespace

TEST_CASE("a recording of attempts is read and played smoothly") {
    Attempts a;
    std::string error;
    REQUIRE_MESSAGE(a.load(recording(), error), error);
    REQUIRE(a.rounds().size() == 1);
    const Attempts::Round& r = a.rounds()[0];
    CHECK(r.landed == 1);
    CHECK(r.last == doctest::Approx(0.5));
    for (double t : {0.0, 0.07, 0.2, 0.33, 0.45, 0.499}) {
        CHECK(a.at(r, 0, t).pos.y == doctest::Approx(20 - 10 * t).epsilon(0.02));
        CHECK(a.at(r, 0, t).status == BodyStatus::Flying);
    }
    CHECK(a.at(r, 0, 0.6).status == BodyStatus::Landed);
    CHECK(a.at(r, 0, 0.6).modules[0].engines[0].throttle == 0);
    CHECK(a.at(r, 1, 0.2).status == BodyStatus::Flying);
    CHECK(a.at(r, 1, 0.31).status == BodyStatus::Destroyed);
    CHECK(a.at(r, 1, 9).pos.x == doctest::Approx(30));
}

TEST_CASE("a broken recording is refused with a reason") {
    Attempts a;
    std::string error;
    CHECK_FALSE(a.load(recording(40), error));
    CHECK(error.find("cut off") != std::string::npos);
    CHECK_FALSE(a.load("nowhere.flights", error));
    CHECK(error.find("Could not open") != std::string::npos);
    std::ofstream("other.flights") << "something else entirely, which is long enough";
    CHECK_FALSE(a.load("other.flights", error));
    std::remove("other.flights");
}
