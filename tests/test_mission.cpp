// The missions on offer, and how hard they are.
#include "doctest.h"
#include "salvus/sim.hpp"

using namespace salvus;

TEST_CASE("the menu offers only finished missions") {
    std::vector<std::string> ready;
    for (const Scenario& s : scenarios()) if (s.ready) ready.push_back(s.id);
    CHECK(ready == std::vector<std::string>{"nominal", "meteor-ascent"});
}
